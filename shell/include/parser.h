#ifndef PARSER_H
#define PARSER_H

// Command types
enum command_type {
    CMD_SIMPLE,     // Regular command
    CMD_PIPE,       // Command with pipe
    CMD_SEQUENTIAL, // Command with semicolon
    CMD_CONDITIONAL // Command with &&
};

// Redirection types
enum redirect_type {
    REDIRECT_NONE,
    REDIRECT_INPUT,    // <
    REDIRECT_OUTPUT,   // >
    REDIRECT_APPEND    // >>
};

struct redirection {
    enum redirect_type type;
    char *filename;
    struct redirection *next;
};

struct parsed_command {
    char **argv;
    int argc;
    int background;  // 1 if ends with &
    struct redirection *redirections;
    enum command_type type;
    struct parsed_command *next;  // For pipes and sequential commands
};

int validate_parse(const char *input);
struct parsed_command *parse_input(const char *input);
void free_command(struct parsed_command *cmd);
void free_redirection(struct redirection *redir);

// New parsing functions
struct parsed_command *parse_sequential(const char *input);
struct parsed_command *parse_pipeline(const char *input);
int has_redirection(const char *input);
int has_pipe(const char *input);
int has_sequential(const char *input);

#endif
