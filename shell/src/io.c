#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include "parser.h"
#include "utils.h"

int redirect_input(const char *filename) {
    int fd = open(filename, O_RDONLY);
    if (fd < 0) {
        fprintf(stderr, "No such file or directory\n");
        return -1;
    }
    if (dup2(fd, STDIN_FILENO) < 0) {
        perror("dup2 input");
        close(fd);
        return -1;
    }
    close(fd);
    return 0;
}

int redirect_output(const char *filename, int append) {
    int flags = O_WRONLY | O_CREAT;
    if (append)
        flags |= O_APPEND;
    else
        flags |= O_TRUNC;

    int fd = open(filename, flags, 0644);
    if (fd < 0) {
        fprintf(stderr, "Unable to create file for writing\n");
        return -1;
    }
    if (dup2(fd, STDOUT_FILENO) < 0) {
        perror("dup2 output");
        close(fd);
        return -1;
    }
    close(fd);
    return 0;
}
