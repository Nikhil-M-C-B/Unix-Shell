#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pwd.h>
#include <signal.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include "builtins.h"
#include "jobs.h"
#include "shell.h"

extern int execute_line(const char *line, int record_history);

static char *history_entries[15];
static int history_count = 0;
static int history_loaded = 0;
static const char *history_filename = "/.mini_shell_history";

static void history_free_all(void)
{
    for (int i = 0; i < history_count; ++i)
    {
        free(history_entries[i]);
        history_entries[i] = NULL;
    }
    history_count = 0;
}

static const char *history_path(void)
{
    static char path[PATH_MAX];
    if (path[0] == '\0')
    {
        snprintf(path, sizeof(path), "%s%s", shell_state.home, history_filename);
    }
    return path;
}

static void history_save(void)
{
    FILE *fp = fopen(history_path(), "w");
    if (!fp)
    {
        return;
    }
    for (int i = 0; i < history_count; ++i)
    {
        fprintf(fp, "%s\n", history_entries[i]);
    }
    fclose(fp);
}

static void history_load(void)
{
    if (history_loaded)
    {
        return;
    }
    history_loaded = 1;

    FILE *fp = fopen(history_path(), "r");
    if (!fp)
    {
        return;
    }

    char *line = NULL;
    size_t cap = 0;
    ssize_t nread;
    while ((nread = getline(&line, &cap, fp)) != -1)
    {
        while (nread > 0 && (line[nread - 1] == '\n' || line[nread - 1] == '\r'))
        {
            line[--nread] = '\0';
        }
        if (nread == 0)
        {
            continue;
        }
        if (history_count < 15)
        {
            history_entries[history_count++] = strdup(line);
        }
        else
        {
            free(history_entries[0]);
            memmove(&history_entries[0], &history_entries[1], sizeof(char *) * 14);
            history_entries[14] = strdup(line);
        }
    }
    free(line);
    fclose(fp);
}

static int parsed_contains_log(const struct parsed_command *parsed)
{
    if (!parsed)
    {
        return 0;
    }
    for (struct command_group *grp = parsed->groups; grp; grp = grp->next)
    {
        for (struct command *cmd = grp->pipeline; cmd; cmd = cmd->next)
        {
            if (cmd->argc > 0 && cmd->argv && cmd->argv[0] && strcmp(cmd->argv[0], "log") == 0)
            {
                return 1;
            }
        }
    }
    return 0;
}

void history_record_line(const struct parsed_command *parsed)
{
    history_load();
    if (!parsed || !parsed->raw || parsed->raw[0] == '\0')
    {
        return;
    }
    if (parsed_contains_log(parsed))
    {
        return;
    }
    if (history_count > 0 && strcmp(history_entries[history_count - 1], parsed->raw) == 0)
    {
        return;
    }

    if (history_count < 15)
    {
        history_entries[history_count++] = strdup(parsed->raw);
    }
    else
    {
        free(history_entries[0]);
        memmove(&history_entries[0], &history_entries[1], sizeof(char *) * 14);
        history_entries[14] = strdup(parsed->raw);
    }
    history_save();
}

static int is_hidden(const struct dirent *de)
{
    return de->d_name[0] == '.';
}

int is_builtin(const char *cmd)
{
    return cmd && (!strcmp(cmd, "hop") || !strcmp(cmd, "reveal") || !strcmp(cmd, "log") ||
                   !strcmp(cmd, "activities") || !strcmp(cmd, "bg") ||
                   !strcmp(cmd, "fg") || !strcmp(cmd, "ping"));
}

static int change_dir(const char *target)
{
    if (chdir(target) != 0)
    {
        puts("No such directory!");
        return 0;
    }
    return 1;
}

static int builtin_hop(struct command *cmd)
{
    const char *home = shell_state.home;
    char current[PATH_MAX];
    if (!getcwd(current, sizeof(current)))
    {
        return 1;
    }

    if (cmd->argc == 1)
    {
        if (change_dir(home))
        {
            strncpy(shell_state.prev_dir, current, sizeof(shell_state.prev_dir) - 1);
            shell_state.prev_dir[sizeof(shell_state.prev_dir) - 1] = '\0';
        }
        return 0;
    }

    for (int i = 1; i < cmd->argc; ++i)
    {
        char next[PATH_MAX];
        if (!strcmp(cmd->argv[i], "."))
        {
            continue;
        }
        if (!strcmp(cmd->argv[i], ".."))
        {
            if (change_dir(".."))
            {
                strncpy(shell_state.prev_dir, current, sizeof(shell_state.prev_dir) - 1);
                shell_state.prev_dir[sizeof(shell_state.prev_dir) - 1] = '\0';
                if (getcwd(current, sizeof(current)))
                {
                    continue;
                }
            }
            continue;
        }
        if (!strcmp(cmd->argv[i], "-"))
        {
            if (shell_state.prev_dir[0] == '\0')
            {
                continue;
            }
            strncpy(next, shell_state.prev_dir, sizeof(next) - 1);
            next[sizeof(next) - 1] = '\0';
        }
        else if (!strcmp(cmd->argv[i], "~"))
        {
            strncpy(next, home, sizeof(next) - 1);
            next[sizeof(next) - 1] = '\0';
        }
        else
        {
            strncpy(next, cmd->argv[i], sizeof(next) - 1);
            next[sizeof(next) - 1] = '\0';
        }

        if (change_dir(next))
        {
            strncpy(shell_state.prev_dir, current, sizeof(shell_state.prev_dir) - 1);
            shell_state.prev_dir[sizeof(shell_state.prev_dir) - 1] = '\0';
            if (!getcwd(current, sizeof(current)))
            {
                current[0] = '\0';
            }
        }
    }
    return 0;
}

static int cmp_strptr(const void *a, const void *b)
{
    const char *const *sa = a;
    const char *const *sb = b;
    return strcmp(*sa, *sb);
}

static int builtin_reveal(struct command *cmd)
{
    int show_all = 0;
    int linewise = 0;
    const char *target = ".";
    int seen_path = 0;

    for (int i = 1; i < cmd->argc; ++i)
    {
        const char *arg = cmd->argv[i];
        if (!seen_path && arg[0] == '-' && arg[1] != '\0')
        {
            for (size_t j = 1; arg[j] != '\0'; ++j)
            {
                if (arg[j] == 'a')
                {
                    show_all = 1;
                }
                else if (arg[j] == 'l')
                {
                    linewise = 1;
                }
            }
            continue;
        }
        if (seen_path)
        {
            puts("reveal: Invalid Syntax!");
            return 1;
        }
        seen_path = 1;
        if (!strcmp(arg, "-"))
        {
            if (shell_state.prev_dir[0] == '\0')
            {
                puts("No such directory!");
                return 1;
            }
            target = shell_state.prev_dir;
        }
        else if (!strcmp(arg, "~"))
        {
            target = shell_state.home;
        }
        else
        {
            target = arg;
        }
    }

    DIR *dir = opendir(target);
    if (!dir)
    {
        puts("No such directory!");
        return 1;
    }

    size_t cap = 32;
    size_t count = 0;
    char **entries = malloc(sizeof(char *) * cap);
    if (!entries)
    {
        closedir(dir);
        return 1;
    }

    struct dirent *de;
    while ((de = readdir(dir)) != NULL)
    {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
        {
            if (!show_all)
            {
                continue;
            }
            continue;
        }
        if (!show_all && is_hidden(de))
        {
            continue;
        }
        if (count == cap)
        {
            cap *= 2;
            char **tmp = realloc(entries, sizeof(char *) * cap);
            if (!tmp)
            {
                break;
            }
            entries = tmp;
        }
        entries[count++] = strdup(de->d_name);
    }
    closedir(dir);

    qsort(entries, count, sizeof(char *), cmp_strptr);
    if (linewise)
    {
        for (size_t i = 0; i < count; ++i)
        {
            puts(entries[i]);
            free(entries[i]);
        }
    }
    else
    {
        for (size_t i = 0; i < count; ++i)
        {
            if (i > 0)
            {
                putchar(' ');
            }
            fputs(entries[i], stdout);
            free(entries[i]);
        }
        if (count > 0)
        {
            putchar('\n');
        }
    }
    free(entries);
    return 0;
}

static int builtin_log(struct command *cmd)
{
    history_load();
    if (cmd->argc == 1)
    {
        for (int i = 0; i < history_count; ++i)
        {
            puts(history_entries[i]);
        }
        return 0;
    }
    if (cmd->argc == 2 && !strcmp(cmd->argv[1], "purge"))
    {
        history_free_all();
        history_save();
        return 0;
    }
    if (cmd->argc == 3 && !strcmp(cmd->argv[1], "execute"))
    {
        char *end = NULL;
        long idx = strtol(cmd->argv[2], &end, 10);
        if (!cmd->argv[2][0] || (end && *end != '\0') || idx <= 0 || idx > history_count)
        {
            puts("log: Invalid Syntax!");
            return 1;
        }
        const char *line = history_entries[history_count - (int)idx];
        return execute_line(line, 0);
    }
    puts("log: Invalid Syntax!");
    return 1;
}

static int builtin_ping(struct command *cmd)
{
    if (cmd->argc != 3)
    {
        puts("Invalid syntax!");
        return 1;
    }
    char *end1 = NULL;
    char *end2 = NULL;
    long pid_l = strtol(cmd->argv[1], &end1, 10);
    long sig_l = strtol(cmd->argv[2], &end2, 10);
    if (!cmd->argv[1][0] || !cmd->argv[2][0] || (end1 && *end1 != '\0') || (end2 && *end2 != '\0'))
    {
        puts("Invalid syntax!");
        return 1;
    }
    if (kill((pid_t)pid_l, 0) != 0)
    {
        puts("No such process found");
        return 1;
    }
    int actual = (int)(sig_l % 32);
    if (kill((pid_t)pid_l, actual) != 0)
    {
        puts("No such process found");
        return 1;
    }
    printf("Sent signal %ld to process with pid %ld\n", sig_l, pid_l);
    return 0;
}

int run_builtin(struct command *cmd)
{
    if (!cmd || cmd->argc == 0 || !cmd->argv || !cmd->argv[0])
    {
        return 0;
    }
    if (!strcmp(cmd->argv[0], "hop"))
    {
        return builtin_hop(cmd);
    }
    if (!strcmp(cmd->argv[0], "reveal"))
    {
        return builtin_reveal(cmd);
    }
    if (!strcmp(cmd->argv[0], "log"))
    {
        return builtin_log(cmd);
    }
    if (!strcmp(cmd->argv[0], "activities"))
    {
        print_jobs();
        return 0;
    }
    if (!strcmp(cmd->argv[0], "ping"))
    {
        return builtin_ping(cmd);
    }
    if (!strcmp(cmd->argv[0], "bg"))
    {
        if (cmd->argc == 1)
        {
            struct job *job = jobs_latest();
            if (!job)
            {
                puts("No such job");
                return 1;
            }
            return resume_job(job->job_num, 0);
        }
        return resume_job(atoi(cmd->argv[1]), 0);
    }
    if (!strcmp(cmd->argv[0], "fg"))
    {
        if (cmd->argc == 1)
        {
            struct job *job = jobs_latest();
            if (!job)
            {
                puts("No such job");
                return 1;
            }
            return resume_job(job->job_num, 1);
        }
        return resume_job(atoi(cmd->argv[1]), 1);
    }
    return 0;
}