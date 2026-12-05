#ifndef LEXER_H
#define LEXER_H

#include "common.h"
#include <stddef.h>

typedef enum {
    TOK_KEYWORD = 0,
    TOK_IDENTIFIER,
    TOK_OPERATOR,
    TOK_INT_CONST,
    TOK_FLOAT_CONST,
    TOK_STRING_LIT,
    TOK_CHAR_LIT,
    TOK_SPECIAL_SYMBOL,
    TOK_PREPROCESSOR,
    TOK_COMMENT,
    TOK_EOF
} TokenType;

typedef struct {
    TokenType type;
    char *lexeme;
    int line;
    int col;
} Token;

typedef struct {
    int total_tokens;
    int keywords;
    int identifiers;
    int operators;
    int constants;
    int string_literals;
    int char_literals;
    int special_symbols;
    int preprocessor_directives;
} TokenSummary;

typedef struct {
    Token *items;
    size_t count;
    size_t capacity;
    TokenSummary summary;
} TokenList;

void token_list_init(TokenList *list);
void token_list_free(TokenList *list);
const char *token_type_name(TokenType type);
int is_c_keyword(const char *word);
void lex_source(const char *source, TokenList *out_tokens, DiagList *diags);

#endif
