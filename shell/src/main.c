#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>
#include "shell.h"
#include "prompt.h"
#include "parser.h"
#include "jobs.h"

struct shell_state shell_state;
static volatile int sigint_received = 0;
static volatile int sigtstp_received = 0;

// Forward declaration
void execute_command(struct parsed_command *cmd);
void sigint_handler(int sig);
void sigtstp_handler(int sig);
void sigchld_handler(int sig);

// Signal handlers
void sigint_handler(int sig) {
    (void)sig;
    sigint_received = 1;
    write(STDOUT_FILENO, "\n", 1);
}

void sigtstp_handler(int sig) {
    (void)sig;
    sigtstp_received = 1;
}

void sigchld_handler(int sig) {
    (void)sig;
    // Reap zombie children
    pid_t pid;
    int status;
    while ((pid = waitpid(-1, &status, WNOHANG)) > 0) {
        // Check if it's a background job and notify
        // This is a simplified version - you might want to enhance it
        if (WIFEXITED(status)) {
            printf("\n%s with pid %d exited normally\n", "Background job", pid);
        }
        jobs_remove(pid);
    }
}

int main(void) {
    // Set up signal handlers
    struct sigaction sa_int, sa_tstp, sa_chld;
    
    sa_int.sa_handler = sigint_handler;
    sigemptyset(&sa_int.sa_mask);
    sa_int.sa_flags = SA_RESTART;
    sigaction(SIGINT, &sa_int, NULL);
    
    sa_tstp.sa_handler = sigtstp_handler;
    sigemptyset(&sa_tstp.sa_mask);
    sa_tstp.sa_flags = SA_RESTART;
    sigaction(SIGTSTP, &sa_tstp, NULL);
    
    sa_chld.sa_handler = sigchld_handler;
    sigemptyset(&sa_chld.sa_mask);
    sa_chld.sa_flags = SA_RESTART | SA_NOCLDSTOP;
    sigaction(SIGCHLD, &sa_chld, NULL);
    
    jobs_init();
    init_prompt();
    shell_loop();
    return 0;
}

void shell_loop(void) {
    char *line = NULL;
    size_t len = 0;
    while (1) {
        display_prompt();
        if (getline(&line, &len, stdin) == -1) {
            printf("\nlogout\n");
            break;
        }
        if (!validate_parse(line)) {
            puts("Invalid Syntax!");
            continue;
        }
        struct parsed_command *cmd = parse_input(line);
        if (cmd && cmd->argc > 0 && cmd->argv[0]) {
            execute_command(cmd);
        }
        if (cmd) {
            free_command(cmd);
        }
    }
    free(line);
}
