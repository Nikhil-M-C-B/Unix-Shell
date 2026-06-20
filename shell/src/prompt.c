#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "prompt.h"
#include "shell.h"

void init_prompt(void)
{
    shell_state.prev_dir[0] = '\0';
}

void display_prompt(void)
{
    char cwd[PATH_MAX];
    char host[256];
    const char *user = getenv("USER");
    if (!user)
    {
        user = "user";
    }
    if (gethostname(host, sizeof(host)) != 0)
    {
        strcpy(host, "host");
    }
    if (!getcwd(cwd, sizeof(cwd)))
    {
        strcpy(cwd, shell_state.home);
    }

    if (strncmp(cwd, shell_state.home, strlen(shell_state.home)) == 0 &&
        (cwd[strlen(shell_state.home)] == '\0' || cwd[strlen(shell_state.home)] == '/'))
    {
        const char *suffix = cwd + strlen(shell_state.home);
        if (*suffix == '\0')
        {
            printf("<%s@%s:~> ", user, host);
        }
        else
        {
            printf("<%s@%s:~%s> ", user, host, suffix);
        }
    }
    else
    {
        printf("<%s@%s:%s> ", user, host, cwd);
    }
    fflush(stdout);
}