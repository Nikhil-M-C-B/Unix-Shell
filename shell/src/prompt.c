#include <stdio.h>
#include <unistd.h>
#include <string.h>
#include <stdlib.h>
#include "prompt.h"
#include "shell.h"

void init_prompt(void) {
    getcwd(shell_state.home, sizeof(shell_state.home));
    shell_state.prev_dir[0] = '\0';
}

void display_prompt(void) {
    char cwd[PATH_MAX];
    getcwd(cwd, sizeof(cwd));
    char *user = getenv("USER");
    char hostname[256];
    gethostname(hostname, sizeof(hostname));
    if (strstr(cwd, shell_state.home) == cwd) {
        printf("<%s@%s:~%s> ", user, hostname, cwd + strlen(shell_state.home));
    } else {
        printf("<%s@%s:%s> ", user, hostname, cwd);
    }
    fflush(stdout);
}
