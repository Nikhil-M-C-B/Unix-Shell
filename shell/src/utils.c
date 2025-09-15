#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "utils.h"

int split_args(char *input, char ***argvp) {
    int argc = 0;
    char *tok, *saveptr;
    char **argv = NULL;
    tok = strtok_r(input, " \t\n", &saveptr);
    while (tok) {
        argv = realloc(argv, sizeof(char*) * (argc+1));
        argv[argc++] = strdup(tok);
        tok = strtok_r(NULL, " \t\n", &saveptr);
    }
    argv = realloc(argv, sizeof(char*) * (argc+1));
    argv[argc] = NULL;
    *argvp = argv;
    return argc;
}

void free_args(char **argv, int argc) {
    int i;
    for (i = 0; i < argc; i++) free(argv[i]);
    free(argv);
}

char *strdup_safe(const char *s) {
    size_t n = strlen(s) + 1;
    char *p = malloc(n);
    if (p) memcpy(p, s, n);
    return p;
}

void print_error(const char *msg) {
    perror(msg);
}
