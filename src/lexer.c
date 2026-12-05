#include "lexer.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *C_KEYWORDS[] = {
    "auto", "break", "case", "char", "const", "continue", "default", "do",
    "double", "else", "enum", "extern", "float", "for", "goto", "if",
    "inline", "int", "long", "register", "restrict", "return", "short",
    "signed", "sizeof", "static", "struct", "switch", "typedef", "union",
    "unsigned", "void", "volatile", "while", "_Bool", "_Complex", "_Imaginary"
};

int is_c_keyword(const char *word) {
    size_t count = sizeof(C_KEYWORDS) / sizeof(C_KEYWORDS[0]);
    for (size_t i = 0; i < count; i++) {
        if (strcmp(word, C_KEYWORDS[i]) == 0) {
            return 1;
        }
    }
    return 0;
}

const char *token_type_name(TokenType type) {
    switch (type) {
        case TOK_KEYWORD: return "Keyword";
        case TOK_IDENTIFIER: return "Identifier";
        case TOK_OPERATOR: return "Operator";
        case TOK_INT_CONST: return "Constant (Int)";
        case TOK_FLOAT_CONST: return "Constant (Float)";
        case TOK_STRING_LIT: return "String Literal";
        case TOK_CHAR_LIT: return "Char Literal";
        case TOK_SPECIAL_SYMBOL: return "Special Symbol";
        case TOK_PREPROCESSOR: return "Preprocessor";
        case TOK_COMMENT: return "Comment";
        case TOK_EOF: return "EOF";
        default: return "Unknown";
    }
}

void token_list_init(TokenList *list) {
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
    memset(&list->summary, 0, sizeof(TokenSummary));
}

void token_list_free(TokenList *list) {
    for (size_t i = 0; i < list->count; i++) {
        free(list->items[i].lexeme);
    }
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
    memset(&list->summary, 0, sizeof(TokenSummary));
}

static void push_token(TokenList *list, TokenType type, const char *start, size_t len, int line, int col) {
    if (list->count == list->capacity) {
        size_t new_cap = list->capacity == 0 ? 64 : list->capacity * 2;
        Token *tmp = (Token *)realloc(list->items, new_cap * sizeof(Token));
        if (!tmp) return;
        list->items = tmp;
        list->capacity = new_cap;
    }

    Token *tok = &list->items[list->count++];
    tok->type = type;
    tok->lexeme = cinc_strndup(start, len);
    tok->line = line;
    tok->col = col;

    if (type != TOK_EOF && type != TOK_COMMENT) {
        list->summary.total_tokens++;
    }
    switch (type) {
        case TOK_KEYWORD: list->summary.keywords++; break;
        case TOK_IDENTIFIER: list->summary.identifiers++; break;
        case TOK_OPERATOR: list->summary.operators++; break;
        case TOK_INT_CONST:
        case TOK_FLOAT_CONST: list->summary.constants++; break;
        case TOK_STRING_LIT: list->summary.string_literals++; break;
        case TOK_CHAR_LIT: list->summary.char_literals++; break;
        case TOK_SPECIAL_SYMBOL: list->summary.special_symbols++; break;
        case TOK_PREPROCESSOR: list->summary.preprocessor_directives++; break;
        default: break;
    }
}

static int is_ident_start(char c) {
    return isalpha((unsigned char)c) || c == '_';
}

static int is_ident_char(char c) {
    return isalnum((unsigned char)c) || c == '_';
}

void lex_source(const char *source, TokenList *out_tokens, DiagList *diags) {
    if (!source) source = "";
    size_t i = 0;
    int line = 1;
    int col = 1;

    while (source[i] != '\0') {
        char c = source[i];

        /* Whitespace */
        if (c == ' ' || c == '\t' || c == '\r') {
            i++;
            col++;
            continue;
        }
        if (c == '\n') {
            i++;
            line++;
            col = 1;
            continue;
        }

        /* Preprocessor directive */
        if (c == '#') {
            size_t start = i;
            int start_col = col;
            while (source[i] != '\0' && source[i] != '\n') {
                i++;
                col++;
            }
            push_token(out_tokens, TOK_PREPROCESSOR, source + start, i - start, line, start_col);
            continue;
        }

        /* Single-line comment */
        if (c == '/' && source[i + 1] == '/') {
            size_t start = i;
            int start_col = col;
            i += 2;
            col += 2;
            while (source[i] != '\0' && source[i] != '\n') {
                i++;
                col++;
            }
            push_token(out_tokens, TOK_COMMENT, source + start, i - start, line, start_col);
            continue;
        }

        /* Multi-line comment */
        if (c == '/' && source[i + 1] == '*') {
            size_t start = i;
            int start_line = line;
            int start_col = col;
            i += 2;
            col += 2;
            int closed = 0;
            while (source[i] != '\0') {
                if (source[i] == '*' && source[i + 1] == '/') {
                    i += 2;
                    col += 2;
                    closed = 1;
                    break;
                }
                if (source[i] == '\n') {
                    line++;
                    col = 1;
                } else {
                    col++;
                }
                i++;
            }
            if (!closed) {
                diag_add(diags, DIAG_ERROR, "Lexical", start_line, start_col,
                         "Unterminated multi-line comment '/*'.",
                         "Add a closing '*/' before the end of the file.");
            }
            push_token(out_tokens, TOK_COMMENT, source + start, i - start, start_line, start_col);
            continue;
        }

        /* String literal */
        if (c == '"') {
            size_t start = i;
            int start_line = line;
            int start_col = col;
            i++;
            col++;
            int closed = 0;
            while (source[i] != '\0') {
                if (source[i] == '\\' && source[i + 1] != '\0') {
                    if (source[i + 1] == '\n') {
                        i += 2;
                        line++;
                        col = 1;
                    } else {
                        i += 2;
                        col += 2;
                    }
                    continue;
                }
                if (source[i] == '"') {
                    i++;
                    col++;
                    closed = 1;
                    break;
                }
                if (source[i] == '\n') {
                    break;
                }
                i++;
                col++;
            }
            if (!closed) {
                diag_add(diags, DIAG_ERROR, "Lexical", start_line, start_col,
                         "Unterminated string literal.",
                         "Add a closing double quote '\"' on the same line.");
            }
            push_token(out_tokens, TOK_STRING_LIT, source + start, i - start, start_line, start_col);
            continue;
        }

        /* Character literal */
        if (c == '\'') {
            size_t start = i;
            int start_line = line;
            int start_col = col;
            i++;
            col++;
            int closed = 0;
            int char_len = 0;
            while (source[i] != '\0' && source[i] != '\n') {
                if (source[i] == '\\' && source[i + 1] != '\0') {
                    i += 2;
                    col += 2;
                    char_len++;
                    continue;
                }
                if (source[i] == '\'') {
                    i++;
                    col++;
                    closed = 1;
                    break;
                }
                i++;
                col++;
                char_len++;
            }
            if (!closed) {
                diag_add(diags, DIAG_ERROR, "Lexical", start_line, start_col,
                         "Unterminated character literal.",
                         "Add a closing single quote '\''.");
            } else if (char_len == 0) {
                diag_add(diags, DIAG_ERROR, "Lexical", start_line, start_col,
                         "Empty character constant ''.",
                         "Place a single character inside the quotes, e.g. 'A'.");
            } else if (char_len > 1) {
                diag_add(diags, DIAG_WARNING, "Lexical", start_line, start_col,
                         "Multi-character constant detected.",
                         "Use double quotes for strings, or a single character for char literals.");
            }
            push_token(out_tokens, TOK_CHAR_LIT, source + start, i - start, start_line, start_col);
            continue;
        }

        /* Number constant (or invalid identifier starting with digit) */
        if (isdigit((unsigned char)c)) {
            size_t start = i;
            int start_col = col;
            int is_float = 0;
            while (isdigit((unsigned char)source[i])) {
                i++;
                col++;
            }
            if (source[i] == '.' && isdigit((unsigned char)source[i + 1])) {
                is_float = 1;
                i++;
                col++;
                while (isdigit((unsigned char)source[i])) {
                    i++;
                    col++;
                }
            }
            /* Check for invalid identifier like 123abc */
            if (is_ident_start(source[i])) {
                while (is_ident_char(source[i])) {
                    i++;
                    col++;
                }
                char *bad = cinc_strndup(source + start, i - start);
                char msg[256];
                snprintf(msg, sizeof(msg), "Invalid identifier or number '%s'.", bad ? bad : "");
                diag_add(diags, DIAG_ERROR, "Lexical", line, start_col, msg,
                         "Identifiers cannot start with a digit. Rename it to start with a letter or '_'.");
                free(bad);
                push_token(out_tokens, TOK_IDENTIFIER, source + start, i - start, line, start_col);
                continue;
            }
            push_token(out_tokens, is_float ? TOK_FLOAT_CONST : TOK_INT_CONST,
                       source + start, i - start, line, start_col);
            continue;
        }

        /* Identifier or Keyword */
        if (is_ident_start(c)) {
            size_t start = i;
            int start_col = col;
            while (is_ident_char(source[i])) {
                i++;
                col++;
            }
            char *word = cinc_strndup(source + start, i - start);
            TokenType type = (word && is_c_keyword(word)) ? TOK_KEYWORD : TOK_IDENTIFIER;
            free(word);
            push_token(out_tokens, type, source + start, i - start, line, start_col);
            continue;
        }

        /* Two-character operators */
        char next = source[i + 1];
        if ((c == '=' && next == '=') || (c == '!' && next == '=') ||
            (c == '<' && next == '=') || (c == '>' && next == '=') ||
            (c == '&' && next == '&') || (c == '|' && next == '|') ||
            (c == '+' && next == '+') || (c == '-' && next == '-') ||
            (c == '+' && next == '=') || (c == '-' && next == '=') ||
            (c == '*' && next == '=') || (c == '/' && next == '=') ||
            (c == '%' && next == '=') || (c == '<' && next == '<') ||
            (c == '>' && next == '>') || (c == '-' && next == '>')) {
            push_token(out_tokens, TOK_OPERATOR, source + i, 2, line, col);
            i += 2;
            col += 2;
            continue;
        }

        /* Single-character operators */
        if (strchr("+-*/%=<>!&|^~", c) != NULL) {
            push_token(out_tokens, TOK_OPERATOR, source + i, 1, line, col);
            i++;
            col++;
            continue;
        }

        /* Special symbols */
        if (strchr("(){}[];,.:?", c) != NULL) {
            push_token(out_tokens, TOK_SPECIAL_SYMBOL, source + i, 1, line, col);
            i++;
            col++;
            continue;
        }

        /* Invalid character */
        {
            char msg[256];
            snprintf(msg, sizeof(msg), "Invalid character '%c' (ASCII %d).",
                     isprint((unsigned char)c) ? c : '?', (unsigned char)c);
            diag_add(diags, DIAG_ERROR, "Lexical", line, col, msg,
                     "Remove or replace this unexpected character.");
            i++;
            col++;
        }
    }

    push_token(out_tokens, TOK_EOF, "", 0, line, col);
}
