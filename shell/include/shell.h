#ifndef SHELL_H
#define SHELL_H

#include <limits.h>
#include <sys/types.h>

struct shell_state
{
    char home[PATH_MAX];
    char prev_dir[PATH_MAX];
    pid_t fg_pgid;
};

extern struct shell_state shell_state;

void shell_loop(void);
void shell_set_foreground_pgid(pid_t pgid);
pid_t shell_get_foreground_pgid(void);

#endif
