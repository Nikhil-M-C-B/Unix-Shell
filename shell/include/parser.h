#ifndef PARSER_H
#define PARSER_H

enum redirect_type
{
    REDIRECT_NONE,
    REDIRECT_INPUT,
    REDIRECT_OUTPUT,
    REDIRECT_APPEND
};

struct command
{
    char **argv;
    int argc;
    char *input_file;
    char *output_file;
    int append_output;
    struct command *next;
};

struct command_group
{
    struct command *pipeline;
    int background;
    struct command_group *next;
};

struct parsed_command
{
    char *raw;
    struct command_group *groups;
};

int validate_parse(const char *input);
struct parsed_command *parse_input(const char *input);
void free_command(struct parsed_command *cmd);

#endif
