#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <errno.h>
#include <limits.h>
#include <pwd.h>
#include "builtins.h"
#include "jobs.h"
#include "utils.h"

// Global variables for directory history
static char *prev_dir = NULL;
static char **history = NULL;
static int history_count = 0;
static int history_capacity = 0;
static const int MAX_HISTORY = 1000;

int is_builtin(const char *cmd) {
    return !strcmp(cmd, "hop") || !strcmp(cmd, "reveal") || !strcmp(cmd, "log") || 
           !strcmp(cmd, "echo") || !strcmp(cmd, "activities") || !strcmp(cmd, "bg") || 
           !strcmp(cmd, "fg");
}

static void add_to_history(const char *command) {
    // Don't add log commands to history
    if (strncmp(command, "log", 3) == 0) return;
    
    // Don't add if same as last command
    if (history_count > 0 && strcmp(history[history_count-1], command) == 0) {
        return;
    }
    
    // Expand history array if needed
    if (history_count >= history_capacity) {
        history_capacity = history_capacity == 0 ? 10 : history_capacity * 2;
        history = realloc(history, history_capacity * sizeof(char*));
    }
    
    // Add command
    history[history_count] = strdup(command);
    history_count++;
    
    // Keep only MAX_HISTORY items
    if (history_count > MAX_HISTORY) {
        free(history[0]);
        for (int i = 1; i < history_count; i++) {
            history[i-1] = history[i];
        }
        history_count--;
    }
}

static int builtin_echo(struct parsed_command *cmd) {
    for (int i = 1; i < cmd->argc; i++) {
        if (i > 1) printf(" ");
        printf("%s", cmd->argv[i]);
    }
    printf("\n");
    return 0;
}

static int builtin_hop(struct parsed_command *cmd) {
    char *target_dir = NULL;
    char *current_cwd = getcwd(NULL, 0);
    
    if (cmd->argc == 1) {
        // No arguments - go to home
        target_dir = getenv("HOME");
    } else if (cmd->argc == 2) {
        if (strcmp(cmd->argv[1], "-") == 0) {
            // Go to previous directory
            if (prev_dir == NULL) {
                // Do nothing when prev_dir is null
                free(current_cwd);
                return 0;
            }
            target_dir = prev_dir;
        } else {
            target_dir = cmd->argv[1];
        }
    } else {
        // Multiple arguments - process each one
        for (int i = 1; i < cmd->argc; i++) {
            char *old_cwd = getcwd(NULL, 0);
            
            if (strcmp(cmd->argv[i], "-") == 0) {
                if (prev_dir != NULL && chdir(prev_dir) == 0) {
                    free(prev_dir);
                    prev_dir = old_cwd;
                } else {
                    printf("No such directory!\n");
                    free(old_cwd);
                }
            } else if (strcmp(cmd->argv[i], "~") == 0) {
                char *home = getenv("HOME");
                if (home && chdir(home) == 0) {
                    free(prev_dir);
                    prev_dir = old_cwd;
                } else {
                    printf("No such directory!\n");
                    free(old_cwd);
                }
            } else if (strcmp(cmd->argv[i], ".") == 0) {
                free(old_cwd); // Stay in current directory
            } else if (strcmp(cmd->argv[i], "..") == 0) {
                if (chdir("..") == 0) {
                    free(prev_dir);
                    prev_dir = old_cwd;
                } else {
                    printf("No such directory!\n");
                    free(old_cwd);
                }
            } else {
                if (chdir(cmd->argv[i]) == 0) {
                    free(prev_dir);
                    prev_dir = old_cwd;
                } else {
                    printf("No such directory!\n");
                    free(old_cwd);
                }
            }
        }
        free(current_cwd);
        return 0;
    }
    
    if (target_dir == NULL) {
        free(current_cwd);
        return 0;
    }
    
    // Expand tilde if needed
    char *expanded_target = target_dir;
    int should_free_expanded = 0;
    if (target_dir && target_dir[0] == '~') {
        char *home = getenv("HOME");
        if (home) {
            if (strlen(target_dir) == 1) {
                expanded_target = home;
            } else if (target_dir[1] == '/') {
                expanded_target = malloc(strlen(home) + strlen(target_dir));
                sprintf(expanded_target, "%s%s", home, target_dir + 1);
                should_free_expanded = 1;
            }
        }
    }
    
    // Change directory
    if (chdir(expanded_target) != 0) {
        printf("No such directory!\n");
        if (should_free_expanded) free(expanded_target);
        free(current_cwd);
        return 1;
    }
    
    if (should_free_expanded) free(expanded_target);
    
    // Update prev_dir
    if (cmd->argc == 2 && strcmp(cmd->argv[1], "-") == 0) {
        // For 'hop -', current_cwd becomes the new prev_dir
        prev_dir = current_cwd;
    } else {
        // For normal hop, save current directory as prev_dir
        if (prev_dir) free(prev_dir);
        prev_dir = current_cwd;
    }
    
    return 0;
}

static int compare_strings(const void *a, const void *b) {
    return strcmp(*(char**)a, *(char**)b);
}

static int builtin_reveal(struct parsed_command *cmd) {
    char *target_dir = ".";
    int show_hidden = 0;
    int long_format = 0;
    
    // Parse arguments
    for (int i = 1; i < cmd->argc; i++) {
        if (strcmp(cmd->argv[i], "-") == 0) {
            if (prev_dir == NULL) {
                printf("No such directory!\n");
                return 1;
            }
            target_dir = prev_dir;
        } else if (cmd->argv[i][0] == '-' && strlen(cmd->argv[i]) > 1) {
            for (size_t j = 1; j < strlen(cmd->argv[i]); j++) {
                if (cmd->argv[i][j] == 'a') show_hidden = 1;
                else if (cmd->argv[i][j] == 'l') long_format = 1;
            }
        } else {
            // Check for too many non-flag arguments
            int non_flag_count = 0;
            for (int k = 1; k < cmd->argc; k++) {
                if (cmd->argv[k][0] != '-') non_flag_count++;
            }
            if (non_flag_count > 1 || cmd->argc > 4) {
                printf("reveal: Invalid Syntax!\n");
                return 1;
            }
            target_dir = cmd->argv[i];
        }
    }
    
    DIR *dir = opendir(target_dir);
    if (!dir) {
        printf("No such directory!\n");
        return 1;
    }
    
    // Collect entries
    char **entries = malloc(1000 * sizeof(char*));
    int count = 0;
    
    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        if (!show_hidden && entry->d_name[0] == '.') {
            continue;
        }
        entries[count] = strdup(entry->d_name);
        count++;
    }
    closedir(dir);
    
    // Sort entries
    qsort(entries, count, sizeof(char*), compare_strings);
    
    // Print entries
    if (long_format) {
        for (int i = 0; i < count; i++) {
            printf("%s\n", entries[i]);
            free(entries[i]);
        }
    } else {
        for (int i = 0; i < count; i++) {
            printf("%s", entries[i]);
            if (i < count - 1) printf(" ");
            free(entries[i]);
        }
        if (count > 0) printf("\n");
    }
    
    free(entries);
    return 0;
}

static int builtin_log(struct parsed_command *cmd) {
    if (cmd->argc == 1) {
        // Print history
        for (int i = 0; i < history_count; i++) {
            printf("%s\n", history[i]);
        }
        return 0;
    }
    
    if (strcmp(cmd->argv[1], "purge") == 0) {
        // Clear history
        for (int i = 0; i < history_count; i++) {
            free(history[i]);
        }
        history_count = 0;
        return 0;
    }
    
    if (strcmp(cmd->argv[1], "execute") == 0) {
        if (cmd->argc < 3) {
            printf("log: Invalid Syntax!\n");
            return 1;
        }
        
        int index = atoi(cmd->argv[2]);
        if (index <= 0 || index > history_count) {
            printf("log: Invalid Syntax!\n");
            return 1;
        }
        
        // Print the command (1-indexed from most recent)
        int hist_index = history_count - index;
        printf("%s\n", history[hist_index]);
        return 0;
    }
    
    printf("log: Invalid Syntax!\n");
    return 1;
}

int run_builtin(struct parsed_command *cmd) {
    if (!cmd || cmd->argc <= 0 || !cmd->argv[0]) return 0;
    
    // Add to history (except log commands)
    static char full_command[1024];
    full_command[0] = '\0';
    for (int i = 0; i < cmd->argc; i++) {
        if (i > 0) strcat(full_command, " ");
        strcat(full_command, cmd->argv[i]);
    }
    add_to_history(full_command);
    
    if (!strcmp(cmd->argv[0], "echo")) {
        return builtin_echo(cmd);
    }
    if (!strcmp(cmd->argv[0], "hop")) {
        return builtin_hop(cmd);
    }
    if (!strcmp(cmd->argv[0], "reveal")) {
        return builtin_reveal(cmd);
    }
    if (!strcmp(cmd->argv[0], "log")) {
        return builtin_log(cmd);
    }
    if (!strcmp(cmd->argv[0], "activities")) {
        print_jobs();
        return 0;
    }
    if (!strcmp(cmd->argv[0], "bg")) {
        if (cmd->argc < 2) {
            printf("bg: job id required\n");
            return 1;
        }
        return resume_job(atoi(cmd->argv[1]), 0);
    }
    if (!strcmp(cmd->argv[0], "fg")) {
        if (cmd->argc < 2) {
            printf("fg: job id required\n");
            return 1;
        }
        return resume_job(atoi(cmd->argv[1]), 1);
    }
    return 0;
}
