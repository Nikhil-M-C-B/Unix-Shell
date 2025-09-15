#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <signal.h>
#include "parser.h"
#include "builtins.h"
#include "utils.h"
#include "jobs.h"

// Function prototypes
int apply_redirections(struct redirection *redirections);
int execute_single_command(struct parsed_command *cmd);
int execute_pipeline(struct parsed_command *cmd_list);
int execute_sequential(struct parsed_command *cmd_list);
void restore_stdio(int stdin_backup, int stdout_backup);

// Apply redirections for a command
int apply_redirections(struct redirection *redirections) {
    struct redirection *redir = redirections;
    while (redir) {
        int fd;
        switch (redir->type) {
            case REDIRECT_INPUT:
                fd = open(redir->filename, O_RDONLY);
                if (fd < 0) {
                    fprintf(stderr, "No such file or directory\n");
                    return -1;
                }
                if (dup2(fd, STDIN_FILENO) < 0) {
                    perror("dup2 input");
                    close(fd);
                    return -1;
                }
                close(fd);
                break;
                
            case REDIRECT_OUTPUT:
                fd = open(redir->filename, O_WRONLY | O_CREAT | O_TRUNC, 0644);
                if (fd < 0) {
                    fprintf(stderr, "Unable to create file for writing\n");
                    return -1;
                }
                if (dup2(fd, STDOUT_FILENO) < 0) {
                    perror("dup2 output");
                    close(fd);
                    return -1;
                }
                close(fd);
                break;
                
            case REDIRECT_APPEND:
                fd = open(redir->filename, O_WRONLY | O_CREAT | O_APPEND, 0644);
                if (fd < 0) {
                    fprintf(stderr, "Unable to create file for writing\n");
                    return -1;
                }
                if (dup2(fd, STDOUT_FILENO) < 0) {
                    perror("dup2 append");
                    close(fd);
                    return -1;
                }
                close(fd);
                break;
                
            case REDIRECT_NONE:
                break;
        }
        redir = redir->next;
    }
    return 0;
}

// Execute a single command (may be builtin or external)
int execute_single_command(struct parsed_command *cmd) {
    if (!cmd || cmd->argc <= 0 || !cmd->argv[0]) return 0;
    
    // Handle builtin commands
    if (is_builtin(cmd->argv[0])) {
        // For builtins, apply redirections in the parent process
        int stdin_backup = dup(STDIN_FILENO);
        int stdout_backup = dup(STDOUT_FILENO);
        
        if (cmd->redirections && apply_redirections(cmd->redirections) < 0) {
            restore_stdio(stdin_backup, stdout_backup);
            return -1;
        }
        
        int result = run_builtin(cmd);
        
        // Restore original stdio
        restore_stdio(stdin_backup, stdout_backup);
        return result;
    }
    
    // Handle external commands
    pid_t pid = fork();
    if (pid == 0) {
        // Child process
        if (cmd->redirections) {
            if (apply_redirections(cmd->redirections) < 0) {
                _exit(1);
            }
        }
        
        execvp(cmd->argv[0], cmd->argv);
        print_error("Command not found!");
        _exit(1);
    } else if (pid > 0) {
        // Parent process
        if (cmd->background) {
            // Add to job list for background processes
            char *cmdline = malloc(1024);
            cmdline[0] = '\0';
            for (int i = 0; i < cmd->argc; i++) {
                if (i > 0) strcat(cmdline, " ");
                strcat(cmdline, cmd->argv[i]);
            }
            jobs_add(pid, cmdline, JOB_RUNNING);
            printf("[%d] %d\n", 1, pid);  // Simple job numbering
            free(cmdline);
            return 0;
        } else {
            // Wait for foreground process
            int status;
            waitpid(pid, &status, 0);
            return WEXITSTATUS(status);
        }
    } else {
        perror("fork");
        return -1;
    }
}

// Execute a pipeline of commands
int execute_pipeline(struct parsed_command *cmd_list) {
    if (!cmd_list) return 0;
    
    struct parsed_command *cmd = cmd_list;
    int pipe_count = 0;
    
    // Count commands in pipeline
    struct parsed_command *temp = cmd;
    while (temp) {
        pipe_count++;
        temp = temp->next;
    }
    
    if (pipe_count == 1) {
        return execute_single_command(cmd);
    }
    
    // Create pipes
    int pipes[pipe_count - 1][2];
    for (int i = 0; i < pipe_count - 1; i++) {
        if (pipe(pipes[i]) < 0) {
            perror("pipe");
            return -1;
        }
    }
    
    // Execute each command in the pipeline
    int cmd_index = 0;
    while (cmd) {
        pid_t pid = fork();
        if (pid == 0) {
            // Child process
            
            // Handle input
            if (cmd_index > 0) {
                // Not the first command, read from previous pipe
                if (dup2(pipes[cmd_index - 1][0], STDIN_FILENO) < 0) {
                    perror("dup2 input pipe");
                    _exit(1);
                }
            }
            
            // Handle output
            if (cmd->next) {
                // Not the last command, write to next pipe
                if (dup2(pipes[cmd_index][1], STDOUT_FILENO) < 0) {
                    perror("dup2 output pipe");
                    _exit(1);
                }
            }
            
            // Close all pipe file descriptors
            for (int i = 0; i < pipe_count - 1; i++) {
                close(pipes[i][0]);
                close(pipes[i][1]);
            }
            
            // Apply additional redirections
            if (cmd->redirections) {
                if (apply_redirections(cmd->redirections) < 0) {
                    _exit(1);
                }
            }
            
            // Execute the command
            if (is_builtin(cmd->argv[0])) {
                int result = run_builtin(cmd);
                _exit(result);
            } else {
                execvp(cmd->argv[0], cmd->argv);
                print_error("Command not found!");
                _exit(1);
            }
        } else if (pid < 0) {
            perror("fork");
            return -1;
        }
        
        cmd = cmd->next;
        cmd_index++;
    }
    
    // Close all pipe file descriptors in parent
    for (int i = 0; i < pipe_count - 1; i++) {
        close(pipes[i][0]);
        close(pipes[i][1]);
    }
    
    // Wait for all children
    int last_status = 0;
    for (int i = 0; i < pipe_count; i++) {
        int status;
        wait(&status);
        if (i == pipe_count - 1) {
            last_status = WEXITSTATUS(status);
        }
    }
    
    return last_status;
}

// Execute sequential commands
int execute_sequential(struct parsed_command *cmd_list) {
    struct parsed_command *cmd = cmd_list;
    int last_status = 0;
    
    while (cmd) {
        if (cmd->type == CMD_PIPE) {
            last_status = execute_pipeline(cmd);
            // Skip to the end of this pipeline
            while (cmd->next && cmd->next->type == CMD_PIPE) {
                cmd = cmd->next;
            }
        } else {
            last_status = execute_single_command(cmd);
        }
        cmd = cmd->next;
    }
    
    return last_status;
}

// Restore stdio file descriptors
void restore_stdio(int stdin_backup, int stdout_backup) {
    if (stdin_backup >= 0) {
        dup2(stdin_backup, STDIN_FILENO);
        close(stdin_backup);
    }
    if (stdout_backup >= 0) {
        dup2(stdout_backup, STDOUT_FILENO);
        close(stdout_backup);
    }
}

// Main execution function
void execute_command(struct parsed_command *cmd) {
    if (!cmd) return;
    
    switch (cmd->type) {
        case CMD_SIMPLE:
            execute_single_command(cmd);
            break;
        case CMD_PIPE:
            execute_pipeline(cmd);
            break;
        case CMD_SEQUENTIAL:
            execute_sequential(cmd);
            break;
        case CMD_CONDITIONAL:
            // TODO: Implement conditional execution (&&)
            execute_sequential(cmd);
            break;
        default:
            execute_single_command(cmd);
            break;
    }
}
