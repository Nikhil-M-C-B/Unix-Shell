#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "parser.h"
#include "utils.h"

enum token_type
{
    TOK_WORD,
    TOK_PIPE,
    TOK_SEMI,
    TOK_AMP,
    TOK_LT,
    TOK_GT,
    TOK_DGREAT,
    TOK_END,
    TOK_INVALID
};

struct token
{
    enum token_type type;
    char *text;
};

struct tokenizer
{
    const char *cur;
    struct token lookahead;
    int has_lookahead;
};

static void free_token(struct token *tok)
{
    if (tok->type == TOK_WORD && tok->text)
    {
        free(tok->text);
    }
    tok->text = NULL;
    tok->type = TOK_INVALID;
}

static void skip_ws(const char **cur)
{
    while (**cur && isspace((unsigned char)**cur))
    {
        (*cur)++;
    }
}

static char *dup_range(const char *start, size_t len)
{
    char *out = malloc(len + 1);
    if (!out)
    {
        return NULL;
    }
    memcpy(out, start, len);
    out[len] = '\0';
    return out;
}

static struct token lex_token(const char **cur)
{
    skip_ws(cur);
    if (**cur == '\0')
    {
        return (struct token){TOK_END, NULL};
    }

    char c = **cur;
    if (c == '|')
    {
        (*cur)++;
        return (struct token){TOK_PIPE, NULL};
    }
    if (c == ';')
    {
        (*cur)++;
        return (struct token){TOK_SEMI, NULL};
    }
    if (c == '&')
    {
        (*cur)++;
        return (struct token){TOK_AMP, NULL};
    }
    if (c == '<')
    {
        (*cur)++;
        return (struct token){TOK_LT, NULL};
    }
    if (c == '>')
    {
        (*cur)++;
        if (**cur == '>')
        {
            (*cur)++;
            return (struct token){TOK_DGREAT, NULL};
        }
        return (struct token){TOK_GT, NULL};
    }

    const char *start = *cur;
    while (**cur)
    {
        c = **cur;
        if (isspace((unsigned char)c) || c == '|' || c == ';' || c == '&' || c == '<' || c == '>')
        {
            break;
        }
        (*cur)++;
    }
    if (*cur == start)
    {
        return (struct token){TOK_INVALID, NULL};
    }
    return (struct token){TOK_WORD, dup_range(start, (size_t)(*cur - start))};
}

static void tokenizer_init(struct tokenizer *tz, const char *input)
{
    tz->cur = input ? input : "";
    tz->has_lookahead = 0;
    tz->lookahead.type = TOK_INVALID;
    tz->lookahead.text = NULL;
}

static struct token tokenizer_peek(struct tokenizer *tz)
{
    if (!tz->has_lookahead)
    {
        tz->lookahead = lex_token(&tz->cur);
        tz->has_lookahead = 1;
    }
    return tz->lookahead;
}

static struct token tokenizer_next(struct tokenizer *tz)
{
    struct token tok = tokenizer_peek(tz);
    tz->has_lookahead = 0;
    tz->lookahead.type = TOK_INVALID;
    tz->lookahead.text = NULL;
    return tok;
}

static void free_command_node(struct command *cmd)
{
    while (cmd)
    {
        struct command *next = cmd->next;
        free_args(cmd->argv, cmd->argc);
        free(cmd->input_file);
        free(cmd->output_file);
        free(cmd);
        cmd = next;
    }
}

static void free_group_list(struct command_group *grp)
{
    while (grp)
    {
        struct command_group *next = grp->next;
        free_command_node(grp->pipeline);
        free(grp);
        grp = next;
    }
}

static struct command *command_new(void)
{
    return calloc(1, sizeof(struct command));
}

static int command_append_arg(struct command *cmd, char *word)
{
    char **tmp = realloc(cmd->argv, sizeof(char *) * (size_t)(cmd->argc + 2));
    if (!tmp)
    {
        free(word);
        return 0;
    }
    cmd->argv = tmp;
    cmd->argv[cmd->argc++] = word;
    cmd->argv[cmd->argc] = NULL;
    return 1;
}

static int parse_atomic(struct tokenizer *tz, struct command **out_cmd)
{
    struct token tok = tokenizer_next(tz);
    if (tok.type != TOK_WORD)
    {
        free_token(&tok);
        return 0;
    }

    struct command *cmd = command_new();
    if (!cmd)
    {
        free_token(&tok);
        return 0;
    }
    if (!command_append_arg(cmd, tok.text))
    {
        free(cmd);
        free_token(&tok);
        return 0;
    }

    for (;;)
    {
        struct token next = tokenizer_peek(tz);
        if (next.type == TOK_WORD)
        {
            next = tokenizer_next(tz);
            if (!command_append_arg(cmd, next.text))
            {
                free_command_node(cmd);
                free_token(&next);
                return 0;
            }
            continue;
        }
        if (next.type == TOK_LT || next.type == TOK_GT || next.type == TOK_DGREAT)
        {
            next = tokenizer_next(tz);
            struct token filename = tokenizer_next(tz);
            if (filename.type != TOK_WORD)
            {
                free_token(&filename);
                free_command_node(cmd);
                return 0;
            }
            if (next.type == TOK_LT)
            {
                free(cmd->input_file);
                cmd->input_file = filename.text;
            }
            else
            {
                free(cmd->output_file);
                cmd->output_file = filename.text;
                cmd->append_output = (next.type == TOK_DGREAT);
            }
            continue;
        }
        break;
    }

    *out_cmd = cmd;
    return 1;
}

static int parse_pipeline(struct tokenizer *tz, struct command **out_head)
{
    struct command *head = NULL;
    struct command *tail = NULL;

    for (;;)
    {
        struct command *cmd = NULL;
        if (!parse_atomic(tz, &cmd))
        {
            free_command_node(head);
            return 0;
        }

        if (!head)
        {
            head = tail = cmd;
        }
        else
        {
            tail->next = cmd;
            tail = cmd;
        }

        struct token next = tokenizer_peek(tz);
        if (next.type == TOK_PIPE)
        {
            tokenizer_next(tz);
            struct token after = tokenizer_peek(tz);
            if (after.type != TOK_WORD)
            {
                free_command_node(head);
                return 0;
            }
            continue;
        }
        if (next.type == TOK_WORD || next.type == TOK_LT || next.type == TOK_GT || next.type == TOK_DGREAT)
        {
            free_command_node(head);
            return 0;
        }
        break;
    }

    *out_head = head;
    return 1;
}

static int parse_groups(struct tokenizer *tz, struct command_group **out_groups)
{
    struct command_group *head = NULL;
    struct command_group *tail = NULL;

    for (;;)
    {
        struct token next = tokenizer_peek(tz);
        if (next.type == TOK_END)
        {
            break;
        }
        if (next.type != TOK_WORD)
        {
            free_group_list(head);
            return 0;
        }

        struct command_group *grp = calloc(1, sizeof(struct command_group));
        if (!grp)
        {
            free_group_list(head);
            return 0;
        }

        if (!parse_pipeline(tz, &grp->pipeline))
        {
            free(grp);
            free_group_list(head);
            return 0;
        }

        if (!head)
        {
            head = tail = grp;
        }
        else
        {
            tail->next = grp;
            tail = grp;
        }

        next = tokenizer_peek(tz);
        if (next.type == TOK_SEMI || next.type == TOK_AMP)
        {
            tokenizer_next(tz);
            if (next.type == TOK_AMP)
            {
                tail->background = 1;
            }

            struct token after = tokenizer_peek(tz);
            if (after.type == TOK_END)
            {
                if (next.type == TOK_SEMI)
                {
                    free_group_list(head);
                    return 0;
                }
                break;
            }
            if (after.type != TOK_WORD)
            {
                free_group_list(head);
                return 0;
            }
            continue;
        }
        if (next.type != TOK_END)
        {
            free_group_list(head);
            return 0;
        }
        break;
    }

    *out_groups = head;
    return 1;
}

int validate_parse(const char *input)
{
    struct parsed_command *cmd = parse_input(input);
    if (!cmd && input && *input)
    {
        return 0;
    }
    if (cmd)
    {
        free_command(cmd);
    }
    return 1;
}

struct parsed_command *parse_input(const char *input)
{
    if (!input)
    {
        return NULL;
    }

    struct parsed_command *parsed = calloc(1, sizeof(struct parsed_command));
    if (!parsed)
    {
        return NULL;
    }
    parsed->raw = strdup_safe(input);
    if (!parsed->raw)
    {
        free(parsed);
        return NULL;
    }

    struct tokenizer tz;
    tokenizer_init(&tz, input);
    if (!parse_groups(&tz, &parsed->groups))
    {
        free(parsed->raw);
        free(parsed);
        return NULL;
    }

    struct token final = tokenizer_peek(&tz);
    if (final.type != TOK_END)
    {
        free_command(parsed);
        return NULL;
    }

    return parsed;
}

void free_command(struct parsed_command *cmd)
{
    if (!cmd)
    {
        return;
    }
    struct command_group *grp = cmd->groups;
    while (grp)
    {
        struct command_group *next = grp->next;
        free_command_node(grp->pipeline);
        free(grp);
        grp = next;
    }
    free(cmd->raw);
    free(cmd);
}
