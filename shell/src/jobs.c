#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <signal.h>
#include <unistd.h>
#include "jobs.h"

static struct job *job_list = NULL;
static int next_job_num = 1;

void jobs_init(void) {
    job_list = NULL;
    next_job_num = 1;
}

void jobs_add(int pid, const char *cmdline, enum job_state state) {
    struct job *new_job = malloc(sizeof(struct job));
    if (!new_job) return;
    new_job->pid = pid;
    new_job->cmdline = strdup(cmdline);
    new_job->state = state;
    new_job->job_num = next_job_num++;
    new_job->next = job_list;
    job_list = new_job;
}

void jobs_remove(int pid) {
    struct job **curr = &job_list;
    while (*curr) {
        if ((*curr)->pid == pid) {
            struct job *to_free = *curr;
            *curr = to_free->next;
            free(to_free->cmdline);
            free(to_free);
            return;
        }
        curr = &(*curr)->next;
    }
}

struct job* jobs_lookup(int job_num) {
    struct job *curr = job_list;
    while (curr) {
        if (curr->job_num == job_num) return curr;
        curr = curr->next;
    }
    return NULL;
}

void jobs_update(pid_t pid, enum job_state state) {
    struct job *curr = job_list;
    while (curr) {
        if (curr->pid == pid) {
            curr->state = state;
            return;
        }
        curr = curr->next;
    }
}

static int cmp_job_name(const void *a, const void *b) {
    struct job *job_a = *(struct job **)a;
    struct job *job_b = *(struct job **)b;
    return strcmp(job_a->cmdline, job_b->cmdline);
}

void jobs_list(void) {
    // Count jobs
    int count = 0;
    struct job *curr = job_list;
    while (curr) {
        count++;
        curr = curr->next;
    }
    if (count == 0) return;

    // Build array for sorting
    struct job **arr = malloc(count * sizeof(struct job *));
    curr = job_list;
    int idx = 0;
    while (curr) {
        arr[idx++] = curr;
        curr = curr->next;
    }

    qsort(arr, count, sizeof(struct job *), cmp_job_name);

    // Print sorted jobs
    for (int i = 0; i < count; i++) {
        printf("[%d] : %s - %s\n",
               arr[i]->job_num,
               arr[i]->cmdline,
               arr[i]->state == JOB_RUNNING ? "Running" : "Stopped");
    }
    free(arr);
}

// Functions expected by builtins
void print_jobs(void) {
    jobs_list();
}

int resume_job(int job_num, int foreground) {
    struct job *job = jobs_lookup(job_num);
    if (!job) {
        printf("No such job\n");
        return 1;
    }
    
    if (foreground) {
        // For fg command
        if (job->state == JOB_RUNNING) {
            // Job is already running, just wait for it
        } else {
            // Resume stopped job
            kill(job->pid, SIGCONT);
            job->state = JOB_RUNNING;
        }
        
        // Wait for job to complete or stop
        int status;
        pid_t result = waitpid(job->pid, &status, WUNTRACED);
        
        if (result > 0) {
            if (WIFSTOPPED(status)) {
                job->state = JOB_STOPPED;
                printf("Stopped %s\n", job->cmdline);
            } else {
                jobs_remove(job->pid);
            }
        }
    } else {
        // For bg command
        if (job->state == JOB_RUNNING) {
            printf("Job already running\n");
            return 0;
        }
        
        kill(job->pid, SIGCONT);
        job->state = JOB_RUNNING;
        printf("%s &\n", job->cmdline);
    }
    
    return 0;
}
