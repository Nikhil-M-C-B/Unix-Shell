#ifndef SHELL_H
#define SHELL_H

#include <limits.h>

struct shell_state {
    char home[PATH_MAX];
    char prev_dir[PATH_MAX];
};

extern struct shell_state shell_state;

void shell_loop(void);

#endif
