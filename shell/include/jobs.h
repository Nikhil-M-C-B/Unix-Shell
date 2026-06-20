#ifndef JOBS_H
#define JOBS_H

#include <sys/types.h>

enum job_state
{
    JOB_RUNNING,
    JOB_STOPPED
};

struct job
{
    int job_num;
    pid_t pid;
    char *name;
    char *cmdline;
    enum job_state state;
    struct job *next;
};

void jobs_init(void);
int jobs_add(pid_t pid, const char *cmdline, enum job_state state);
void jobs_remove(pid_t pid);
void jobs_list(void);
struct job *jobs_lookup(int job_num);
struct job *jobs_latest(void);
struct job *jobs_find_pid(pid_t pid);
void jobs_update(pid_t pid, enum job_state state);
void jobs_reap_completed(void);
void jobs_kill_all(void);

void print_jobs(void);
int resume_job(int job_num, int foreground);

#endif
