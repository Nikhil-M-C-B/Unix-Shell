#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "builtins.h"
#include "jobs.h"
#include "parser.h"
#include "shell.h"

static void write_message(const char *msg)
{
    write(STDOUT_FILENO, msg, strlen(msg));
}

static void restore_stdio(int in_backup, int out_backup)
{
    if (in_backup >= 0)
    {
        dup2(in_backup, STDIN_FILENO);
        close(in_backup);
    }
    if (out_backup >= 0)
    {
        dup2(out_backup, STDOUT_FILENO);
        close(out_backup);
    }
}

void shell_set_foreground_pgid(pid_t pgid)
{
    shell_state.fg_pgid = pgid;
}

pid_t shell_get_foreground_pgid(void)
{
    return shell_state.fg_pgid;
}

static int apply_redirections(const struct command *cmd)
{
    if (!cmd)
    {
        return 0;
    }

    if (cmd->input_file)
    {
        int fd = open(cmd->input_file, O_RDONLY);
        if (fd < 0)
        {
            puts("No such file or directory");
            return -1;
        }
        if (dup2(fd, STDIN_FILENO) < 0)
        {
            close(fd);
            return -1;
        }
        close(fd);
    }

    if (cmd->output_file)
    {
        int flags = O_WRONLY | O_CREAT | (cmd->append_output ? O_APPEND : O_TRUNC);
        int fd = open(cmd->output_file, flags, 0644);
        if (fd < 0)
        {
            puts("Unable to create file for writing");
            return -1;
        }
        if (dup2(fd, STDOUT_FILENO) < 0)
        {
            close(fd);
            return -1;
        }
        close(fd);
    }

    return 0;
}

static int wait_for_pid(pid_t pid, const char *raw, int background_job)
{
    int status = 0;
    pid_t ret;
    do
    {
        ret = waitpid(pid, &status, WUNTRACED);
    } while (ret < 0 && errno == EINTR);

    shell_set_foreground_pgid(0);

    if (ret > 0 && WIFSTOPPED(status))
    {
        int job_num = jobs_add(pid, raw, JOB_STOPPED);
        if (job_num > 0)
        {
            struct job *job = jobs_lookup(job_num);
            if (job)
            {
                printf("[%d] Stopped %s\n", job->job_num, job->name ? job->name : "");
            }
        }
        return 128;
    }

    if (background_job)
    {
        return 0;
    }

    if (ret > 0 && WIFEXITED(status))
    {
        return WEXITSTATUS(status);
    }
    if (ret > 0 && WIFSIGNALED(status))
    {
        return 128 + WTERMSIG(status);
    }
    return 0;
}

static int execute_one_foreground(struct command *cmd, const char *raw)
{
    if (!cmd || cmd->argc == 0)
    {
        return 0;
    }

    if (is_builtin(cmd->argv[0]))
    {
        int stdin_backup = dup(STDIN_FILENO);
        int stdout_backup = dup(STDOUT_FILENO);
        if (apply_redirections(cmd) < 0)
        {
            restore_stdio(stdin_backup, stdout_backup);
            return 1;
        }
        int rc = run_builtin(cmd);
        fflush(stdout);
        fflush(stderr);
        restore_stdio(stdin_backup, stdout_backup);
        (void)raw;
        return rc;
    }

    pid_t pid = fork();
    if (pid < 0)
    {
        return 1;
    }
    if (pid == 0)
    {
        setpgid(0, 0);
        if (apply_redirections(cmd) < 0)
        {
            _exit(1);
        }
        execvp(cmd->argv[0], cmd->argv);
        write_message("Command not found!\n");
        _exit(1);
    }

    setpgid(pid, pid);
    shell_set_foreground_pgid(pid);
    int rc = wait_for_pid(pid, raw, 0);
    if (rc != 128)
    {
        jobs_remove(pid);
    }
    return rc;
}

static void close_pipe_fds(int (*pipes)[2], int count)
{
    for (int i = 0; i < count; ++i)
    {
        close(pipes[i][0]);
        close(pipes[i][1]);
    }
}

static int execute_pipeline_foreground(struct command *head, const char *raw)
{
    int count = 0;
    for (struct command *c = head; c; c = c->next)
    {
        ++count;
    }
    if (count <= 1)
    {
        return execute_one_foreground(head, raw);
    }

    int (*pipes)[2] = calloc((size_t)(count - 1), sizeof(int[2]));
    pid_t *pids = calloc((size_t)count, sizeof(pid_t));
    if (!pipes || !pids)
    {
        free(pipes);
        free(pids);
        return 1;
    }
    for (int i = 0; i < count - 1; ++i)
    {
        if (pipe(pipes[i]) < 0)
        {
            close_pipe_fds(pipes, i);
            free(pipes);
            free(pids);
            return 1;
        }
    }

    struct command *cmd = head;
    pid_t leader = -1;
    for (int i = 0; i < count; ++i, cmd = cmd->next)
    {
        pid_t pid = fork();
        if (pid < 0)
        {
            close_pipe_fds(pipes, count - 1);
            free(pipes);
            free(pids);
            return 1;
        }
        if (pid == 0)
        {
            if (leader == -1)
            {
                leader = getpid();
            }
            setpgid(0, leader == -1 ? 0 : leader);

            if (i > 0)
            {
                dup2(pipes[i - 1][0], STDIN_FILENO);
            }
            if (i < count - 1)
            {
                dup2(pipes[i][1], STDOUT_FILENO);
            }
            close_pipe_fds(pipes, count - 1);
            if (apply_redirections(cmd) < 0)
            {
                _exit(1);
            }
            if (is_builtin(cmd->argv[0]))
            {
                int rc = run_builtin(cmd);
                fflush(stdout);
                fflush(stderr);
                _exit(rc);
            }
            execvp(cmd->argv[0], cmd->argv);
            write_message("Command not found!\n");
            _exit(1);
        }
        if (leader == -1)
        {
            leader = pid;
            shell_set_foreground_pgid(leader);
        }
        setpgid(pid, leader);
        pids[i] = pid;
    }

    close_pipe_fds(pipes, count - 1);
    free(pipes);

    int rc = 0;
    for (int i = 0; i < count; ++i)
    {
        int status = 0;
        pid_t ret;
        do
        {
            ret = waitpid(pids[i], &status, WUNTRACED);
        } while (ret < 0 && errno == EINTR);
        if (ret > 0 && WIFSTOPPED(status))
        {
            int job_num = jobs_add(leader, raw, JOB_STOPPED);
            if (job_num > 0)
            {
                struct job *job = jobs_lookup(job_num);
                if (job)
                {
                    printf("[%d] Stopped %s\n", job->job_num, job->name ? job->name : "");
                }
            }
            rc = 128;
            break;
        }
        if (ret > 0 && WIFSIGNALED(status))
        {
            rc = 128 + WTERMSIG(status);
        }
        else if (ret > 0 && WIFEXITED(status))
        {
            rc = WEXITSTATUS(status);
        }
    }

    shell_set_foreground_pgid(0);
    free(pids);
    return rc;
}

static int execute_pipeline_background(struct command *head, const char *raw)
{
    pid_t pid = fork();
    if (pid < 0)
    {
        return 1;
    }
    if (pid == 0)
    {
        setpgid(0, 0);
        if (head && !head->input_file) {
            int devnull = open("/dev/null", O_RDONLY);
            if (devnull >= 0) {
                dup2(devnull, STDIN_FILENO);
                close(devnull);
            }
        }
        int rc = execute_pipeline_foreground(head, raw);
        _exit(rc);
    }

    setpgid(pid, pid);
    int job_num = jobs_add(pid, raw, JOB_RUNNING);
    if (job_num > 0)
    {
        printf("[%d] %d\n", job_num, (int)pid);
    }
    return 0;
}

static int execute_group(struct command_group *group, const char *raw)
{
    if (!group || !group->pipeline)
    {
        return 0;
    }
    if (group->background)
    {
        return execute_pipeline_background(group->pipeline, raw);
    }
    return execute_pipeline_foreground(group->pipeline, raw);
}

int execute_line(const char *line, int record_history)
{
    if (!line)
    {
        return 0;
    }

    struct parsed_command *parsed = parse_input(line);
    if (!parsed)
    {
        puts("Invalid Syntax!");
        return 1;
    }

    if (record_history)
    {
        history_record_line(parsed);
    }

    int rc = 0;
    for (struct command_group *grp = parsed->groups; grp; grp = grp->next)
    {
        rc = execute_group(grp, parsed->raw);
    }

    free_command(parsed);
    return rc;
}

void execute_command(struct parsed_command *cmd)
{
    if (!cmd)
    {
        return;
    }
    if (cmd->raw)
    {
        execute_line(cmd->raw, 0);
    }
}