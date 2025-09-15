#ifndef JOBS_H
#define JOBS_H

#include <sys/types.h>

enum job_state { JOB_RUNNING, JOB_STOPPED };
struct job {
    int job_num;
    pid_t pid;
    char *cmdline;
    enum job_state state;
    struct job *next;
};

void jobs_init(void);
void jobs_add(int pid, const char *cmdline, enum job_state state);
void jobs_remove(int pid);
void jobs_list(void);
struct job* jobs_lookup(int job_num);
void jobs_update(pid_t pid, enum job_state state);

// Functions for builtins
void print_jobs(void);
int resume_job(int job_num, int foreground);

#endif
