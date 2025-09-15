#ifndef UTILS_H
#define UTILS_H

int split_args(char *input, char ***argvp);
void free_args(char **argv, int argc);
char *strdup_safe(const char *s);
void print_error(const char *msg);

#endif
