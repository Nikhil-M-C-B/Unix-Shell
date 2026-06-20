#include <signal.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "jobs.h"
#include "shell.h"

static struct job *job_list = NULL;
static int next_job_num = 1;

static char *dup_name(const char *cmdline)
{
    while (*cmdline && (*cmdline == ' ' || *cmdline == '\t' || *cmdline == '\n' || *cmdline == '\r'))
    {
        ++cmdline;
    }
    const char *end = cmdline;
    while (*end && !(*end == ' ' || *end == '\t' || *end == '\n' || *end == '\r'))
    {
        ++end;
    }
    size_t len = (size_t)(end - cmdline);
    char *name = malloc(len + 1);
    if (!name)
    {
        return NULL;
    }
    memcpy(name, cmdline, len);
    name[len] = '\0';
    return name;
}

void jobs_init(void)
{
    job_list = NULL;
    next_job_num = 1;
}

int jobs_add(pid_t pid, const char *cmdline, enum job_state state)
{
    struct job *job = calloc(1, sizeof(struct job));
    if (!job)
    {
        return -1;
    }
    job->job_num = next_job_num++;
    job->pid = pid;
    job->cmdline = strdup(cmdline ? cmdline : "");
    job->name = dup_name(cmdline ? cmdline : "");
    job->state = state;
    job->next = job_list;
    job_list = job;
    return job->job_num;
}

void jobs_remove(pid_t pid)
{
    struct job **cur = &job_list;
    while (*cur)
    {
        if ((*cur)->pid == pid)
        {
            struct job *victim = *cur;
            *cur = victim->next;
            free(victim->name);
            free(victim->cmdline);
            free(victim);
            return;
        }
        cur = &(*cur)->next;
    }
}

struct job *jobs_lookup(int job_num)
{
    for (struct job *job = job_list; job; job = job->next)
    {
        if (job->job_num == job_num)
        {
            return job;
        }
    }
    return NULL;
}

struct job *jobs_latest(void)
{
    return job_list;
}

struct job *jobs_find_pid(pid_t pid)
{
    for (struct job *job = job_list; job; job = job->next)
    {
        if (job->pid == pid)
        {
            return job;
        }
    }
    return NULL;
}

void jobs_update(pid_t pid, enum job_state state)
{
    struct job *job = jobs_find_pid(pid);
    if (job)
    {
        job->state = state;
    }
}

static int cmp_job_ptrs(const void *a, const void *b)
{
    const struct job *ja = *(const struct job **)a;
    const struct job *jb = *(const struct job **)b;
    return strcmp(ja->name ? ja->name : "", jb->name ? jb->name : "");
}

void jobs_list(void)
{
    int count = 0;
    for (struct job *job = job_list; job; job = job->next)
    {
        ++count;
    }
    if (count == 0)
    {
        return;
    }

    struct job **arr = malloc(sizeof(*arr) * (size_t)count);
    if (!arr)
    {
        return;
    }
    int idx = 0;
    for (struct job *job = job_list; job; job = job->next)
    {
        arr[idx++] = job;
    }
    qsort(arr, (size_t)count, sizeof(*arr), cmp_job_ptrs);
    for (int i = 0; i < count; ++i)
    {
        printf("[%d] : %s - %s\n", arr[i]->pid, arr[i]->name ? arr[i]->name : "", arr[i]->state == JOB_RUNNING ? "Running" : "Stopped");
    }
    free(arr);
}

void print_jobs(void)
{
    jobs_reap_completed();
    jobs_list();
}

static void print_completion(pid_t pid, int stopped, int signaled)
{
    struct job *job = jobs_find_pid(pid);
    if (!job)
    {
        return;
    }
    if (stopped)
    {
        job->state = JOB_STOPPED;
        printf("[%d] Stopped %s\n", job->job_num, job->name ? job->name : "");
        return;
    }
    if (signaled)
    {
        printf("%s with pid %d exited abnormally\n", job->name ? job->name : "", (int)pid);
    }
    else
    {
        printf("%s with pid %d exited normally\n", job->name ? job->name : "", (int)pid);
    }
    jobs_remove(pid);
}

void jobs_reap_completed(void)
{
    int status = 0;
    pid_t pid;
    while ((pid = waitpid(-1, &status, WNOHANG | WUNTRACED)) > 0)
    {
        if (WIFSTOPPED(status))
        {
            print_completion(pid, 1, 0);
            continue;
        }
        if (WIFSIGNALED(status))
        {
            print_completion(pid, 0, 1);
            continue;
        }
        if (WIFEXITED(status))
        {
            print_completion(pid, 0, 0);
            continue;
        }
        jobs_remove(pid);
    }
}

void jobs_kill_all(void)
{
    for (struct job *job = job_list; job; job = job->next)
    {
        kill(job->pid, SIGKILL);
    }
    while (job_list)
    {
        struct job *next = job_list->next;
        free(job_list->name);
        free(job_list->cmdline);
        free(job_list);
        job_list = next;
    }
}

static struct job *job_by_number(int job_num)
{
    return jobs_lookup(job_num);
}

int resume_job(int job_num, int foreground)
{
    struct job *job = job_by_number(job_num);
    if (!job)
    {
        puts("No such job");
        return 1;
    }

    if (foreground)
    {
        printf("%s\n", job->cmdline ? job->cmdline : "");
        if (job->state == JOB_STOPPED)
        {
            kill(job->pid, SIGCONT);
            job->state = JOB_RUNNING;
        }

        shell_set_foreground_pgid(job->pid);
        int status = 0;
        pid_t ret;
        do
        {
            ret = waitpid(job->pid, &status, WUNTRACED);
        } while (ret < 0 && errno == EINTR);
        shell_set_foreground_pgid(0);

        if (ret > 0 && WIFSTOPPED(status))
        {
            job->state = JOB_STOPPED;
            printf("[%d] Stopped %s\n", job->job_num, job->name ? job->name : "");
            return 0;
        }
        if (ret > 0)
        {
            jobs_remove(job->pid);
        }
        return 0;
    }

    if (job->state == JOB_RUNNING)
    {
        puts("Job already running");
        return 0;
    }

    kill(job->pid, SIGCONT);
    job->state = JOB_RUNNING;
    printf("[%d] %s &\n", job->job_num, job->name ? job->name : "");
    return 0;
}