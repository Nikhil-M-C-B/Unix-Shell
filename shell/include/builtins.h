#ifndef BUILTINS_H
#define BUILTINS_H

#include "parser.h"

int is_builtin(const char *cmd);
int run_builtin(struct parsed_command *cmd);

#endif
