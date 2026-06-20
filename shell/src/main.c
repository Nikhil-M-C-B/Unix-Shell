#include <ctype.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "parser.h"
#include "prompt.h"
#include "shell.h"
#include "jobs.h"

struct shell_state shell_state;

extern int execute_line(const char *line, int record_history);

static void sigint_handler(int sig)
{
    (void)sig;
    pid_t pgid = shell_get_foreground_pgid();
    if (pgid > 0)
    {
        kill(-pgid, SIGINT);
        write(STDOUT_FILENO, "\n", 1);
    }
}

static void sigtstp_handler(int sig)
{
    (void)sig;
    pid_t pgid = shell_get_foreground_pgid();
    if (pgid > 0)
    {
        kill(-pgid, SIGTSTP);
        write(STDOUT_FILENO, "\n", 1);
    }
}

static void install_handlers(void)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;

    sa.sa_handler = sigint_handler;
    sigaction(SIGINT, &sa, NULL);

    sa.sa_handler = sigtstp_handler;
    sigaction(SIGTSTP, &sa, NULL);
}

void shell_loop(void)
{
    char *line = NULL;
    size_t cap = 0;

    for (;;)
    {
        jobs_reap_completed();
        display_prompt();
        ssize_t nread = getline(&line, &cap, stdin);
        if (nread < 0)
        {
            puts("logout");
            jobs_kill_all();
            break;
        }

        while (nread > 0 && (line[nread - 1] == '\n' || line[nread - 1] == '\r'))
        {
            line[--nread] = '\0';
        }
        
        int only_ws = 1;
        for (int i = 0; i < nread; i++) {
            if (!isspace((unsigned char)line[i])) {
                only_ws = 0;
                break;
            }
        }
        if (only_ws)
        {
            continue;
        }

        execute_line(line, 1);
    }
    free(line);
}

int main(void)
{
    if (!getcwd(shell_state.home, sizeof(shell_state.home)))
    {
        strcpy(shell_state.home, ".");
    }
    shell_state.prev_dir[0] = '\0';
    shell_state.fg_pgid = 0;

    jobs_init();
    init_prompt();
    install_handlers();
    shell_loop();
    return 0;
}