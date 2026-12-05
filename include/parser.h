#ifndef PARSER_H
#define PARSER_H

#include "common.h"
#include "lexer.h"
#include "symtab.h"
#include <stddef.h>

typedef enum {
    NODE_PROGRAM = 0,
    NODE_FUNC_DECL,
    NODE_VAR_DECL,
    NODE_BLOCK,
    NODE_IF,
    NODE_WHILE,
    NODE_DO_WHILE,
    NODE_FOR,
    NODE_RETURN,
    NODE_EXPR_STMT,
    NODE_ASSIGN,
    NODE_BINARY,
    NODE_UNARY,
    NODE_CALL,
    NODE_IDENT,
    NODE_INT_LIT,
    NODE_FLOAT_LIT,
    NODE_STRING_LIT,
    NODE_CHAR_LIT
} ASTNodeKind;

typedef struct ASTNode ASTNode;

typedef struct {
    ASTNode **items;
    size_t count;
    size_t capacity;
} ASTNodeList;

struct ASTNode {
    ASTNodeKind kind;
    int line;
    int col;
    char text[128];
    char data_type[32];
    ASTNode *left;
    ASTNode *right;
    ASTNode *cond;
    ASTNode *init;
    ASTNode *step;
    ASTNode *then_branch;
    ASTNode *else_branch;
    ASTNodeList children;
};

typedef struct {
    char open_char;
    char close_char;
    int open_line;
    int open_col;
    int close_line;
    int close_col;
    int matched;
} BracketMatch;

typedef struct {
    BracketMatch *items;
    size_t count;
    size_t capacity;
    int unmatched_count;
} BracketList;

void bracket_list_init(BracketList *list);
void bracket_list_free(BracketList *list);
void check_brackets(const TokenList *tokens, BracketList *brackets, DiagList *diags);

ASTNode *parse_program(const TokenList *tokens, BracketList *brackets,
                       DiagList *diags, int *syntax_ok);
void ast_free(ASTNode *node);

#endif
