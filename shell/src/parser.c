#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "parser.h"
#include "utils.h"

int validate_parse(const char *input) {
    return 1; // Basic validation - could be enhanced
}

// Helper function to check for operators
int has_pipe(const char *input) {
    return strchr(input, '|') != NULL;
}

int has_sequential(const char *input) {
    return strchr(input, ';') != NULL;
}

int has_redirection(const char *input) {
    return strchr(input, '<') != NULL || strchr(input, '>') != NULL;
}

// Parse redirections from a command string
struct redirection *parse_redirections(char *input, char ***argv_out, int *argc_out) {
    struct redirection *head = NULL, *tail = NULL;
    char **temp_argv = NULL;
    int temp_argc = 0;
    char *token, *saveptr;
    
    token = strtok_r(input, " \t\n", &saveptr);
    while (token) {
        if (strcmp(token, "<") == 0) {
            token = strtok_r(NULL, " \t\n", &saveptr);
            if (token) {
                struct redirection *redir = malloc(sizeof(struct redirection));
                redir->type = REDIRECT_INPUT;
                redir->filename = strdup(token);
                redir->next = NULL;
                if (!head) head = redir;
                else tail->next = redir;
                tail = redir;
            }
        } else if (strcmp(token, ">") == 0) {
            token = strtok_r(NULL, " \t\n", &saveptr);
            if (token) {
                struct redirection *redir = malloc(sizeof(struct redirection));
                redir->type = REDIRECT_OUTPUT;
                redir->filename = strdup(token);
                redir->next = NULL;
                if (!head) head = redir;
                else tail->next = redir;
                tail = redir;
            }
        } else if (strcmp(token, ">>") == 0) {
            token = strtok_r(NULL, " \t\n", &saveptr);
            if (token) {
                struct redirection *redir = malloc(sizeof(struct redirection));
                redir->type = REDIRECT_APPEND;
                redir->filename = strdup(token);
                redir->next = NULL;
                if (!head) head = redir;
                else tail->next = redir;
                tail = redir;
            }
        } else {
            // Regular argument
            temp_argv = realloc(temp_argv, sizeof(char*) * (temp_argc + 1));
            temp_argv[temp_argc++] = strdup(token);
        }
        token = strtok_r(NULL, " \t\n", &saveptr);
    }
    
    // Add NULL terminator
    temp_argv = realloc(temp_argv, sizeof(char*) * (temp_argc + 1));
    temp_argv[temp_argc] = NULL;
    
    *argv_out = temp_argv;
    *argc_out = temp_argc;
    return head;
}

// Parse a single command (may have redirections)
struct parsed_command *parse_simple_command(const char *input) {
    struct parsed_command *cmd = malloc(sizeof(struct parsed_command));
    char *copy = strdup_safe(input);
    
    // Initialize command
    cmd->type = CMD_SIMPLE;
    cmd->background = 0;
    cmd->next = NULL;
    cmd->redirections = NULL;
    
    // Check for background process (&)
    char *amp = strrchr(copy, '&');
    if (amp) {
        cmd->background = 1;
        *amp = '\0';  // Remove & from command
    }
    
    // Parse redirections and arguments
    if (has_redirection(copy)) {
        cmd->redirections = parse_redirections(copy, &cmd->argv, &cmd->argc);
    } else {
        cmd->argc = split_args(copy, &cmd->argv);
    }
    
    free(copy);
    return cmd;
}

// Parse pipeline (commands separated by |)
struct parsed_command *parse_pipeline(const char *input) {
    struct parsed_command *head = NULL, *tail = NULL;
    char *copy = strdup_safe(input);
    char *token, *saveptr;
    
    token = strtok_r(copy, "|", &saveptr);
    while (token) {
        // Trim whitespace
        while (isspace(*token)) token++;
        char *end = token + strlen(token) - 1;
        while (end > token && isspace(*end)) *end-- = '\0';
        
        struct parsed_command *cmd = parse_simple_command(token);
        cmd->type = CMD_PIPE;
        
        if (!head) head = cmd;
        else tail->next = cmd;
        tail = cmd;
        
        token = strtok_r(NULL, "|", &saveptr);
    }
    
    free(copy);
    return head;
}

// Parse sequential commands (commands separated by ;)
struct parsed_command *parse_sequential(const char *input) {
    struct parsed_command *head = NULL, *tail = NULL;
    char *copy = strdup_safe(input);
    char *token, *saveptr;
    
    token = strtok_r(copy, ";", &saveptr);
    while (token) {
        // Trim whitespace
        while (isspace(*token)) token++;
        char *end = token + strlen(token) - 1;
        while (end > token && isspace(*end)) *end-- = '\0';
        
        struct parsed_command *cmd;
        if (has_pipe(token)) {
            cmd = parse_pipeline(token);
        } else {
            cmd = parse_simple_command(token);
            cmd->type = CMD_SEQUENTIAL;
        }
        
        if (!head) head = cmd;
        else {
            // Find the end of the current command chain
            struct parsed_command *curr = tail;
            while (curr->next) curr = curr->next;
            curr->next = cmd;
        }
        tail = cmd;
        
        token = strtok_r(NULL, ";", &saveptr);
    }
    
    free(copy);
    return head;
}

// Main parsing function
struct parsed_command *parse_input(const char *input) {
    if (!input || strlen(input) == 0) {
        return NULL;
    }
    
    if (has_sequential(input)) {
        return parse_sequential(input);
    } else if (has_pipe(input)) {
        return parse_pipeline(input);
    } else {
        return parse_simple_command(input);
    }
}

// Free redirection structures
void free_redirection(struct redirection *redir) {
    while (redir) {
        struct redirection *next = redir->next;
        free(redir->filename);
        free(redir);
        redir = next;
    }
}

// Free command structures
void free_command(struct parsed_command *cmd) {
    while (cmd) {
        struct parsed_command *next = cmd->next;
        if (cmd->argv) {
            free_args(cmd->argv, cmd->argc);
        }
        free_redirection(cmd->redirections);
        free(cmd);
        cmd = next;
    }
}
