#include "parser.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void bracket_list_init(BracketList *list) {
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
    list->unmatched_count = 0;
}

void bracket_list_free(BracketList *list) {
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
    list->unmatched_count = 0;
}

static void push_bracket_match(BracketList *list, BracketMatch m) {
    if (list->count == list->capacity) {
        size_t new_cap = list->capacity == 0 ? 32 : list->capacity * 2;
        BracketMatch *tmp = (BracketMatch *)realloc(list->items, new_cap * sizeof(BracketMatch));
        if (!tmp) return;
        list->items = tmp;
        list->capacity = new_cap;
    }
    list->items[list->count++] = m;
    if (!m.matched) {
        list->unmatched_count++;
    }
}

typedef struct {
    char ch;
    int line;
    int col;
} BracketStackItem;

static char matching_close(char open) {
    if (open == '(') return ')';
    if (open == '{') return '}';
    if (open == '[') return ']';
    return '\0';
}

static char matching_open(char close) {
    if (close == ')') return '(';
    if (close == '}') return '{';
    if (close == ']') return '[';
    return '\0';
}

void check_brackets(const TokenList *tokens, BracketList *brackets, DiagList *diags) {
    size_t stack_cap = 64;
    size_t stack_top = 0;
    BracketStackItem *stack = (BracketStackItem *)malloc(stack_cap * sizeof(BracketStackItem));
    if (!stack) return;

    for (size_t i = 0; i < tokens->count; i++) {
        const Token *t = &tokens->items[i];
        if (t->type != TOK_SPECIAL_SYMBOL || !t->lexeme) continue;
        char c = t->lexeme[0];
        if (c == '(' || c == '{' || c == '[') {
            if (stack_top == stack_cap) {
                stack_cap *= 2;
                BracketStackItem *tmp = (BracketStackItem *)realloc(stack, stack_cap * sizeof(BracketStackItem));
                if (!tmp) break;
                stack = tmp;
            }
            stack[stack_top++] = (BracketStackItem){c, t->line, t->col};
        } else if (c == ')' || c == '}' || c == ']') {
            char expected_open = matching_open(c);
            if (stack_top > 0 && stack[stack_top - 1].ch == expected_open) {
                BracketStackItem top = stack[--stack_top];
                BracketMatch m = {top.ch, c, top.line, top.col, t->line, t->col, 1};
                push_bracket_match(brackets, m);
            } else {
                BracketMatch m = {expected_open, c, 0, 0, t->line, t->col, 0};
                push_bracket_match(brackets, m);
                char msg[256];
                snprintf(msg, sizeof(msg), "Unmatched closing bracket '%c'.", c);
                diag_add(diags, DIAG_ERROR, "Syntax", t->line, t->col, msg,
                         "Remove this extra closing bracket or add its matching opening bracket.");
            }
        }
    }

    while (stack_top > 0) {
        BracketStackItem top = stack[--stack_top];
        BracketMatch m = {top.ch, matching_close(top.ch), top.line, top.col, 0, 0, 0};
        push_bracket_match(brackets, m);
        char msg[256];
        snprintf(msg, sizeof(msg), "Unmatched opening bracket '%c'.", top.ch);
        char hint[256];
        snprintf(hint, sizeof(hint), "Add a closing '%c' to match '%c' at line %d, col %d.",
                 matching_close(top.ch), top.ch, top.line, top.col);
        diag_add(diags, DIAG_ERROR, "Syntax", top.line, top.col, msg, hint);
    }

    free(stack);
}

/* ---------- AST Helpers ---------- */

static ASTNode *new_node(ASTNodeKind kind, int line, int col, const char *text) {
    ASTNode *n = (ASTNode *)calloc(1, sizeof(ASTNode));
    if (!n) return NULL;
    n->kind = kind;
    n->line = line;
    n->col = col;
    if (text) {
        snprintf(n->text, sizeof(n->text), "%s", text);
    }
    return n;
}

static void add_child(ASTNode *parent, ASTNode *child) {
    if (!parent || !child) return;
    if (parent->children.count == parent->children.capacity) {
        size_t new_cap = parent->children.capacity == 0 ? 8 : parent->children.capacity * 2;
        ASTNode **tmp = (ASTNode **)realloc(parent->children.items, new_cap * sizeof(ASTNode *));
        if (!tmp) return;
        parent->children.items = tmp;
        parent->children.capacity = new_cap;
    }
    parent->children.items[parent->children.count++] = child;
}

void ast_free(ASTNode *node) {
    if (!node) return;
    ast_free(node->left);
    ast_free(node->right);
    ast_free(node->cond);
    ast_free(node->init);
    ast_free(node->step);
    ast_free(node->then_branch);
    ast_free(node->else_branch);
    for (size_t i = 0; i < node->children.count; i++) {
        ast_free(node->children.items[i]);
    }
    free(node->children.items);
    free(node);
}

/* ---------- Parser State ---------- */

typedef struct {
    const Token **tokens;
    size_t count;
    size_t pos;
    DiagList *diags;
    int had_error;
} Parser;

static const Token *peek(Parser *p) {
    if (p->pos < p->count) return p->tokens[p->pos];
    return p->tokens[p->count - 1];
}

static const Token *prev_tok(Parser *p) {
    if (p->pos > 0) return p->tokens[p->pos - 1];
    return p->tokens[0];
}

static const Token *advance(Parser *p) {
    const Token *t = peek(p);
    if (t->type != TOK_EOF) p->pos++;
    return t;
}

static int check_lexeme(Parser *p, const char *lex) {
    const Token *t = peek(p);
    return t->type != TOK_EOF && strcmp(t->lexeme, lex) == 0;
}

static int match_lexeme(Parser *p, const char *lex) {
    if (check_lexeme(p, lex)) {
        advance(p);
        return 1;
    }
    return 0;
}

static void parse_error(Parser *p, int line, int col, const char *msg, const char *hint) {
    p->had_error = 1;
    diag_add(p->diags, DIAG_ERROR, "Syntax", line, col, msg, hint);
}

static void expect_semicolon(Parser *p) {
    if (match_lexeme(p, ";")) return;
    const Token *prev = prev_tok(p);
    const Token *cur = peek(p);
    char msg[256];
    snprintf(msg, sizeof(msg), "Missing ';' after '%s' (before '%s').",
             prev->lexeme, cur->type == TOK_EOF ? "EOF" : cur->lexeme);
    parse_error(p, prev->line, prev->col + (int)strlen(prev->lexeme), msg,
                "Add a semicolon ';' at the end of the statement.");
}

static void synchronize(Parser *p) {
    while (peek(p)->type != TOK_EOF) {
        if (prev_tok(p)->lexeme && strcmp(prev_tok(p)->lexeme, ";") == 0) return;
        if (check_lexeme(p, "}") || check_lexeme(p, "if") ||
            check_lexeme(p, "while") || check_lexeme(p, "for") ||
            check_lexeme(p, "return") || check_lexeme(p, "int") ||
            check_lexeme(p, "float") || check_lexeme(p, "char") ||
            check_lexeme(p, "double") || check_lexeme(p, "void")) {
            return;
        }
        advance(p);
    }
}

static int is_type_keyword(const Token *t) {
    if (t->type != TOK_KEYWORD) return 0;
    const char *w = t->lexeme;
    return strcmp(w, "int") == 0 || strcmp(w, "float") == 0 ||
           strcmp(w, "double") == 0 || strcmp(w, "char") == 0 ||
           strcmp(w, "void") == 0 || strcmp(w, "long") == 0 ||
           strcmp(w, "short") == 0 || strcmp(w, "unsigned") == 0 ||
           strcmp(w, "signed") == 0;
}

static ASTNode *parse_expr(Parser *p);
static ASTNode *parse_stmt(Parser *p);
static ASTNode *parse_block(Parser *p);

static ASTNode *parse_primary(Parser *p) {
    const Token *t = peek(p);
    if (t->type == TOK_INT_CONST) {
        advance(p);
        return new_node(NODE_INT_LIT, t->line, t->col, t->lexeme);
    }
    if (t->type == TOK_FLOAT_CONST) {
        advance(p);
        return new_node(NODE_FLOAT_LIT, t->line, t->col, t->lexeme);
    }
    if (t->type == TOK_STRING_LIT) {
        advance(p);
        return new_node(NODE_STRING_LIT, t->line, t->col, t->lexeme);
    }
    if (t->type == TOK_CHAR_LIT) {
        advance(p);
        return new_node(NODE_CHAR_LIT, t->line, t->col, t->lexeme);
    }
    if (t->type == TOK_IDENTIFIER) {
        advance(p);
        return new_node(NODE_IDENT, t->line, t->col, t->lexeme);
    }
    if (match_lexeme(p, "(")) {
        ASTNode *expr = parse_expr(p);
        if (!match_lexeme(p, ")")) {
            parse_error(p, peek(p)->line, peek(p)->col,
                        "Expected ')' after expression.",
                        "Add a closing parenthesis ')'.");
        }
        return expr;
    }

    char msg[256];
    snprintf(msg, sizeof(msg), "Unexpected token '%s' in expression.",
             t->type == TOK_EOF ? "EOF" : t->lexeme);
    parse_error(p, t->line, t->col, msg,
                "Check for missing operands, extra operators, or invalid syntax.");
    if (t->type != TOK_EOF && !check_lexeme(p, ";") && !check_lexeme(p, ")")) {
        advance(p);
    }
    return new_node(NODE_INT_LIT, t->line, t->col, "0");
}

static ASTNode *parse_postfix(Parser *p) {
    ASTNode *node = parse_primary(p);
    while (1) {
        if (match_lexeme(p, "(")) {
            ASTNode *call = new_node(NODE_CALL, node->line, node->col, node->text);
            ast_free(node);
            if (!check_lexeme(p, ")")) {
                do {
                    add_child(call, parse_expr(p));
                } while (match_lexeme(p, ","));
            }
            if (!match_lexeme(p, ")")) {
                parse_error(p, peek(p)->line, peek(p)->col,
                            "Expected ')' after function arguments.",
                            "Close the function call with ')'.");
            }
            node = call;
        } else if (check_lexeme(p, "++") || check_lexeme(p, "--")) {
            const Token *op = advance(p);
            ASTNode *u = new_node(NODE_UNARY, op->line, op->col, op->lexeme);
            u->left = node;
            strcpy(u->data_type, "post");
            node = u;
        } else {
            break;
        }
    }
    return node;
}

static ASTNode *parse_unary(Parser *p) {
    if (check_lexeme(p, "-") || check_lexeme(p, "+") ||
        check_lexeme(p, "!") || check_lexeme(p, "++") ||
        check_lexeme(p, "--") || check_lexeme(p, "&") ||
        check_lexeme(p, "*")) {
        const Token *op = advance(p);
        ASTNode *u = new_node(NODE_UNARY, op->line, op->col, op->lexeme);
        u->left = parse_unary(p);
        strcpy(u->data_type, "pre");
        return u;
    }
    return parse_postfix(p);
}

static ASTNode *parse_mul(Parser *p) {
    ASTNode *left = parse_unary(p);
    while (check_lexeme(p, "*") || check_lexeme(p, "/") || check_lexeme(p, "%")) {
        const Token *op = advance(p);
        ASTNode *bin = new_node(NODE_BINARY, op->line, op->col, op->lexeme);
        bin->left = left;
        bin->right = parse_unary(p);
        left = bin;
    }
    return left;
}

static ASTNode *parse_add(Parser *p) {
    ASTNode *left = parse_mul(p);
    while (check_lexeme(p, "+") || check_lexeme(p, "-")) {
        const Token *op = advance(p);
        ASTNode *bin = new_node(NODE_BINARY, op->line, op->col, op->lexeme);
        bin->left = left;
        bin->right = parse_mul(p);
        left = bin;
    }
    return left;
}

static ASTNode *parse_rel(Parser *p) {
    ASTNode *left = parse_add(p);
    while (check_lexeme(p, "<") || check_lexeme(p, "<=") ||
           check_lexeme(p, ">") || check_lexeme(p, ">=")) {
        const Token *op = advance(p);
        ASTNode *bin = new_node(NODE_BINARY, op->line, op->col, op->lexeme);
        bin->left = left;
        bin->right = parse_add(p);
        left = bin;
    }
    return left;
}

static ASTNode *parse_eq(Parser *p) {
    ASTNode *left = parse_rel(p);
    while (check_lexeme(p, "==") || check_lexeme(p, "!=")) {
        const Token *op = advance(p);
        ASTNode *bin = new_node(NODE_BINARY, op->line, op->col, op->lexeme);
        bin->left = left;
        bin->right = parse_rel(p);
        left = bin;
    }
    return left;
}

static ASTNode *parse_and(Parser *p) {
    ASTNode *left = parse_eq(p);
    while (check_lexeme(p, "&&")) {
        const Token *op = advance(p);
        ASTNode *bin = new_node(NODE_BINARY, op->line, op->col, op->lexeme);
        bin->left = left;
        bin->right = parse_eq(p);
        left = bin;
    }
    return left;
}

static ASTNode *parse_or(Parser *p) {
    ASTNode *left = parse_and(p);
    while (check_lexeme(p, "||")) {
        const Token *op = advance(p);
        ASTNode *bin = new_node(NODE_BINARY, op->line, op->col, op->lexeme);
        bin->left = left;
        bin->right = parse_and(p);
        left = bin;
    }
    return left;
}

static ASTNode *parse_assign(Parser *p) {
    ASTNode *left = parse_or(p);
    if (check_lexeme(p, "=") || check_lexeme(p, "+=") ||
        check_lexeme(p, "-=") || check_lexeme(p, "*=") ||
        check_lexeme(p, "/=") || check_lexeme(p, "%=")) {
        const Token *op = advance(p);
        ASTNode *assign = new_node(NODE_ASSIGN, op->line, op->col, op->lexeme);
        assign->left = left;
        assign->right = parse_assign(p);
        return assign;
    }
    return left;
}

static ASTNode *parse_expr(Parser *p) {
    return parse_assign(p);
}

static void parse_type_spec(Parser *p, char *out_type, size_t out_sz) {
    out_type[0] = '\0';
    while (is_type_keyword(peek(p))) {
        const Token *t = advance(p);
        if (out_type[0] != '\0') {
            strncat(out_type, " ", out_sz - strlen(out_type) - 1);
        }
        strncat(out_type, t->lexeme, out_sz - strlen(out_type) - 1);
    }
    /* Skip optional pointer stars */
    while (match_lexeme(p, "*")) {
        strncat(out_type, "*", out_sz - strlen(out_type) - 1);
    }
}

static ASTNode *parse_var_decl_after_type(Parser *p, const char *type_str, int line, int col, int need_semi) {
    ASTNode *group = new_node(NODE_BLOCK, line, col, "decl_group");
    do {
        const Token *id = peek(p);
        if (id->type != TOK_IDENTIFIER) {
            char msg[256];
            snprintf(msg, sizeof(msg), "Invalid variable declaration: expected identifier, got '%s'.",
                     id->type == TOK_EOF ? "EOF" : id->lexeme);
            parse_error(p, id->line, id->col, msg,
                        "Use a valid C identifier starting with a letter or '_'.");
            break;
        }
        advance(p);
        ASTNode *decl = new_node(NODE_VAR_DECL, id->line, id->col, id->lexeme);
        snprintf(decl->data_type, sizeof(decl->data_type), "%s", type_str);

        /* Optional array brackets */
        if (match_lexeme(p, "[")) {
            if (!check_lexeme(p, "]")) {
                decl->cond = parse_expr(p);
            }
            if (!match_lexeme(p, "]")) {
                parse_error(p, peek(p)->line, peek(p)->col,
                            "Expected ']' in array declaration.",
                            "Close the array size brackets with ']'.");
            }
        }

        if (match_lexeme(p, "=")) {
            decl->right = parse_expr(p);
        }
        add_child(group, decl);
    } while (match_lexeme(p, ","));

    if (need_semi) {
        expect_semicolon(p);
    }
    if (group->children.count == 1) {
        ASTNode *single = group->children.items[0];
        group->children.items[0] = NULL;
        ast_free(group);
        return single;
    }
    return group;
}

static ASTNode *parse_block(Parser *p) {
    const Token *open = peek(p);
    if (!match_lexeme(p, "{")) {
        parse_error(p, open->line, open->col, "Expected '{' to start block.",
                    "Wrap the block body in curly braces '{ ... }'.");
        return new_node(NODE_BLOCK, open->line, open->col, "{}");
    }
    ASTNode *blk = new_node(NODE_BLOCK, open->line, open->col, "{}");
    while (peek(p)->type != TOK_EOF && !check_lexeme(p, "}")) {
        size_t before = p->pos;
        ASTNode *st = parse_stmt(p);
        if (st) add_child(blk, st);
        if (p->pos == before && peek(p)->type != TOK_EOF) {
            advance(p);
        }
    }
    if (!match_lexeme(p, "}")) {
        parse_error(p, peek(p)->line, peek(p)->col, "Expected '}' to close block.",
                    "Add a closing curly brace '}'.");
    }
    return blk;
}

static ASTNode *parse_stmt(Parser *p) {
    const Token *t = peek(p);

    if (match_lexeme(p, ";")) {
        return new_node(NODE_BLOCK, t->line, t->col, "empty");
    }

    if (check_lexeme(p, "{")) {
        return parse_block(p);
    }

    if (is_type_keyword(t)) {
        char type_str[32];
        parse_type_spec(p, type_str, sizeof(type_str));
        return parse_var_decl_after_type(p, type_str, t->line, t->col, 1);
    }

    if (match_lexeme(p, "if")) {
        ASTNode *node = new_node(NODE_IF, t->line, t->col, "if");
        if (!match_lexeme(p, "(")) {
            parse_error(p, peek(p)->line, peek(p)->col,
                        "Expected '(' after 'if'.",
                        "Enclose the if-condition in parentheses: if (cond).");
        } else {
            if (check_lexeme(p, ")")) {
                parse_error(p, peek(p)->line, peek(p)->col,
                            "Empty condition in 'if' statement.",
                            "Provide a boolean or arithmetic condition inside 'if (...)'.");
            } else {
                node->cond = parse_expr(p);
            }
            if (!match_lexeme(p, ")")) {
                parse_error(p, peek(p)->line, peek(p)->col,
                            "Expected ')' after 'if' condition.",
                            "Close the if-condition with ')'.");
            }
        }
        node->then_branch = parse_stmt(p);
        if (match_lexeme(p, "else")) {
            node->else_branch = parse_stmt(p);
        }
        return node;
    }

    if (match_lexeme(p, "else")) {
        parse_error(p, t->line, t->col,
                    "'else' without a matching 'if'.",
                    "Remove this 'else' or ensure it directly follows an 'if' statement.");
        return parse_stmt(p);
    }

    if (match_lexeme(p, "while")) {
        ASTNode *node = new_node(NODE_WHILE, t->line, t->col, "while");
        if (!match_lexeme(p, "(")) {
            parse_error(p, peek(p)->line, peek(p)->col,
                        "Expected '(' after 'while'.",
                        "Use syntax: while (condition) { ... }");
        } else {
            if (check_lexeme(p, ")")) {
                parse_error(p, peek(p)->line, peek(p)->col,
                            "Empty condition in 'while' loop.",
                            "Provide a loop condition inside 'while (...)'.");
            } else {
                node->cond = parse_expr(p);
            }
            if (!match_lexeme(p, ")")) {
                parse_error(p, peek(p)->line, peek(p)->col,
                            "Expected ')' after 'while' condition.",
                            "Close the while-condition with ')'.");
            }
        }
        node->then_branch = parse_stmt(p);
        return node;
    }

    if (match_lexeme(p, "do")) {
        ASTNode *node = new_node(NODE_DO_WHILE, t->line, t->col, "do-while");
        node->then_branch = parse_stmt(p);
        if (!match_lexeme(p, "while")) {
            parse_error(p, peek(p)->line, peek(p)->col,
                        "Expected 'while' after 'do' body.",
                        "A do-while loop must end with: while (condition);");
        } else {
            if (match_lexeme(p, "(")) {
                node->cond = parse_expr(p);
                if (!match_lexeme(p, ")")) {
                    parse_error(p, peek(p)->line, peek(p)->col,
                                "Expected ')' after do-while condition.",
                                "Close the condition with ')'.");
                }
            } else {
                parse_error(p, peek(p)->line, peek(p)->col,
                            "Expected '(' after 'while' in do-while loop.",
                            "Use syntax: do { ... } while (cond);");
            }
            expect_semicolon(p);
        }
        return node;
    }

    if (match_lexeme(p, "for")) {
        ASTNode *node = new_node(NODE_FOR, t->line, t->col, "for");
        if (!match_lexeme(p, "(")) {
            parse_error(p, peek(p)->line, peek(p)->col,
                        "Expected '(' after 'for'.",
                        "Use syntax: for (init; cond; step) { ... }");
        } else {
            if (!check_lexeme(p, ";")) {
                if (is_type_keyword(peek(p))) {
                    char type_str[32];
                    const Token *dt = peek(p);
                    parse_type_spec(p, type_str, sizeof(type_str));
                    node->init = parse_var_decl_after_type(p, type_str, dt->line, dt->col, 0);
                } else {
                    node->init = parse_expr(p);
                }
            }
            if (!match_lexeme(p, ";")) {
                parse_error(p, peek(p)->line, peek(p)->col,
                            "Expected ';' after for-loop initializer.",
                            "Separate the 3 parts of a for-loop with semicolons ';'.");
            }
            if (!check_lexeme(p, ";")) {
                node->cond = parse_expr(p);
            }
            if (!match_lexeme(p, ";")) {
                parse_error(p, peek(p)->line, peek(p)->col,
                            "Expected ';' after for-loop condition.",
                            "Separate the condition and step with ';'.");
            }
            if (!check_lexeme(p, ")")) {
                node->step = parse_expr(p);
            }
            if (!match_lexeme(p, ")")) {
                parse_error(p, peek(p)->line, peek(p)->col,
                            "Expected ')' after for-loop header.",
                            "Close the for-loop header with ')'.");
            }
        }
        node->then_branch = parse_stmt(p);
        return node;
    }

    if (match_lexeme(p, "return")) {
        ASTNode *node = new_node(NODE_RETURN, t->line, t->col, "return");
        if (!check_lexeme(p, ";")) {
            node->left = parse_expr(p);
        }
        expect_semicolon(p);
        return node;
    }

    /* Expression statement */
    ASTNode *expr = parse_expr(p);
    /* Check if another expression token follows without operator or semicolon */
    const Token *nxt = peek(p);
    if (nxt->type == TOK_IDENTIFIER || nxt->type == TOK_INT_CONST || nxt->type == TOK_FLOAT_CONST) {
        if (nxt->line == prev_tok(p)->line) {
            char msg[256];
            snprintf(msg, sizeof(msg), "Missing operator or ';' before '%s'.", nxt->lexeme);
            parse_error(p, nxt->line, nxt->col, msg,
                        "Insert an arithmetic/assignment operator or end the statement with ';'.");
            synchronize(p);
            ASTNode *st = new_node(NODE_EXPR_STMT, t->line, t->col, "expr");
            st->left = expr;
            return st;
        }
    }
    expect_semicolon(p);
    ASTNode *st = new_node(NODE_EXPR_STMT, t->line, t->col, "expr");
    st->left = expr;
    return st;
}

static ASTNode *parse_top_level(Parser *p) {
    const Token *t = peek(p);
    if (!is_type_keyword(t)) {
        char msg[256];
        snprintf(msg, sizeof(msg), "Expected declaration or function definition, got '%s'.",
                 t->type == TOK_EOF ? "EOF" : t->lexeme);
        parse_error(p, t->line, t->col, msg,
                    "Top-level code must be a variable declaration or function definition.");
        synchronize(p);
        if (peek(p)->type != TOK_EOF) advance(p);
        return NULL;
    }

    char type_str[32];
    parse_type_spec(p, type_str, sizeof(type_str));
    const Token *id = peek(p);
    if (id->type != TOK_IDENTIFIER) {
        parse_error(p, id->line, id->col,
                    "Expected identifier after type specifier.",
                    "Provide a valid variable or function name.");
        synchronize(p);
        return NULL;
    }
    advance(p);

    /* Function declaration / definition */
    if (match_lexeme(p, "(")) {
        ASTNode *fn = new_node(NODE_FUNC_DECL, id->line, id->col, id->lexeme);
        snprintf(fn->data_type, sizeof(fn->data_type), "%s", type_str);

        if (!check_lexeme(p, ")")) {
            if (check_lexeme(p, "void") &&
                p->pos + 1 < p->count &&
                strcmp(p->tokens[p->pos + 1]->lexeme, ")") == 0) {
                advance(p);
            } else {
                do {
                    if (!is_type_keyword(peek(p))) {
                        parse_error(p, peek(p)->line, peek(p)->col,
                                    "Expected parameter type in function signature.",
                                    "Specify parameter types such as 'int x'.");
                        break;
                    }
                    char ptype[32];
                    const Token *pt = peek(p);
                    parse_type_spec(p, ptype, sizeof(ptype));
                    ASTNode *param = NULL;
                    if (peek(p)->type == TOK_IDENTIFIER) {
                        const Token *pid = advance(p);
                        param = new_node(NODE_VAR_DECL, pid->line, pid->col, pid->lexeme);
                    } else {
                        param = new_node(NODE_VAR_DECL, pt->line, pt->col, "_param");
                    }
                    snprintf(param->data_type, sizeof(param->data_type), "%s", ptype);
                    add_child(fn, param);
                } while (match_lexeme(p, ","));
            }
        }
        if (!match_lexeme(p, ")")) {
            parse_error(p, peek(p)->line, peek(p)->col,
                        "Expected ')' after parameter list.",
                        "Close the function parameter list with ')'.");
        }
        if (check_lexeme(p, "{")) {
            fn->then_branch = parse_block(p);
        } else {
            expect_semicolon(p);
        }
        return fn;
    }

    /* Global variable declaration */
    ASTNode *decl = new_node(NODE_VAR_DECL, id->line, id->col, id->lexeme);
    snprintf(decl->data_type, sizeof(decl->data_type), "%s", type_str);
    if (match_lexeme(p, "=")) {
        decl->right = parse_expr(p);
    }
    if (match_lexeme(p, ",")) {
        ASTNode *group = new_node(NODE_BLOCK, id->line, id->col, "decl_group");
        add_child(group, decl);
        do {
            const Token *nid = peek(p);
            if (nid->type != TOK_IDENTIFIER) {
                parse_error(p, nid->line, nid->col, "Expected variable name after ','.",
                            "Provide a valid identifier.");
                break;
            }
            advance(p);
            ASTNode *d2 = new_node(NODE_VAR_DECL, nid->line, nid->col, nid->lexeme);
            snprintf(d2->data_type, sizeof(d2->data_type), "%s", type_str);
            if (match_lexeme(p, "=")) {
                d2->right = parse_expr(p);
            }
            add_child(group, d2);
        } while (match_lexeme(p, ","));
        expect_semicolon(p);
        return group;
    }
    expect_semicolon(p);
    return decl;
}

ASTNode *parse_program(const TokenList *tokens, BracketList *brackets,
                       DiagList *diags, int *syntax_ok) {
    check_brackets(tokens, brackets, diags);

    const Token **filtered = (const Token **)malloc(tokens->count * sizeof(Token *));
    size_t fcount = 0;
    for (size_t i = 0; i < tokens->count; i++) {
        TokenType tp = tokens->items[i].type;
        if (tp != TOK_COMMENT && tp != TOK_PREPROCESSOR) {
            filtered[fcount++] = &tokens->items[i];
        }
    }

    Parser p = {filtered, fcount, 0, diags, 0};
    ASTNode *root = new_node(NODE_PROGRAM, 1, 1, "program");

    while (peek(&p)->type != TOK_EOF) {
        size_t before = p.pos;
        ASTNode *top = parse_top_level(&p);
        if (top) add_child(root, top);
        if (p.pos == before && peek(&p)->type != TOK_EOF) {
            advance(&p);
        }
    }

    free(filtered);
    if (syntax_ok) {
        *syntax_ok = (!p.had_error && brackets->unmatched_count == 0) ? 1 : 0;
    }
    return root;
}
