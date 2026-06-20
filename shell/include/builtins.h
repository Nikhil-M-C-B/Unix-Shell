#ifndef BUILTINS_H
#define BUILTINS_H

#include "parser.h"

int is_builtin(const char *cmd);
int run_builtin(struct command *cmd);
void history_record_line(const struct parsed_command *parsed);

#endif
