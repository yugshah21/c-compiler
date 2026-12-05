#include "common.h"
#include "lexer.h"
#include "parser.h"
#include "symtab.h"
#include "semantic.h"
#include "ir.h"
#include "vm.h"
#include "json_out.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *read_stream_all(FILE *fp) {
    size_t cap = 4096;
    size_t len = 0;
    char *buf = (char *)malloc(cap);
    if (!buf) return NULL;

    size_t n;
    while ((n = fread(buf + len, 1, cap - len - 1, fp)) > 0) {
        len += n;
        if (cap - len - 1 == 0) {
            cap *= 2;
            char *tmp = (char *)realloc(buf, cap);
            if (!tmp) {
                free(buf);
                return NULL;
            }
            buf = tmp;
        }
    }
    buf[len] = '\0';
    return buf;
}

static void print_text_report(const TokenList *tokens, const BracketList *brackets,
                              const DiagList *diags, const SymbolTable *symtab,
                              int syntax_ok, int semantic_ok,
                              const TACList *tac, const VMResult *vm) {
    printf("=== C in C: Smart Compiler Report ===\n\n");

    printf("[1] TOKEN SUMMARY\n");
    printf("  Total Tokens: %d | Keywords: %d | Identifiers: %d | Operators: %d\n",
           tokens->summary.total_tokens, tokens->summary.keywords,
           tokens->summary.identifiers, tokens->summary.operators);
    printf("  Constants: %d | Strings: %d | Chars: %d | Symbols: %d | Preprocessor: %d\n\n",
           tokens->summary.constants, tokens->summary.string_literals,
           tokens->summary.char_literals, tokens->summary.special_symbols,
           tokens->summary.preprocessor_directives);

    printf("[2] TOKEN TABLE (%zu entries)\n", tokens->count);
    for (size_t i = 0; i < tokens->count; i++) {
        const Token *t = &tokens->items[i];
        if (t->type == TOK_EOF) continue;
        printf("  %-20s | %-18s | L%-3d C%-3d\n",
               t->lexeme, token_type_name(t->type), t->line, t->col);
    }
    printf("\n");

    printf("[3] BRACKET MATCHING (Unmatched: %d)\n", brackets->unmatched_count);
    for (size_t i = 0; i < brackets->count; i++) {
        const BracketMatch *b = &brackets->items[i];
        if (b->matched) {
            printf("  [OK] '%c' (L%d:C%d) <-> '%c' (L%d:C%d)\n",
                   b->open_char, b->open_line, b->open_col,
                   b->close_char, b->close_line, b->close_col);
        } else {
            printf("  [UNMATCHED] '%c' / '%c' at L%d:C%d\n",
                   b->open_char, b->close_char,
                   b->open_line ? b->open_line : b->close_line,
                   b->open_col ? b->open_col : b->close_col);
        }
    }
    printf("\n");

    printf("[4] SYNTAX & SEMANTIC STATUS\n");
    printf("  Syntax Analysis  : %s\n", syntax_ok ? "PASSED" : "FAILED");
    printf("  Semantic Analysis: %s\n\n", semantic_ok ? "PASSED" : "FAILED");

    printf("[5] SYMBOL TABLE (%zu entries)\n", symtab->count);
    for (size_t i = 0; i < symtab->count; i++) {
        const Symbol *s = &symtab->items[i];
        printf("  %-14s | %-10s | %-10s | L%-3d | %dB | init=%s\n",
               s->name, s->data_type, s->scope, s->line, s->size_bytes, s->initial_value);
    }
    printf("\n");

    printf("[6] DIAGNOSTICS (Errors: %d, Warnings: %d)\n",
           diags->error_count, diags->warning_count);
    for (size_t i = 0; i < diags->count; i++) {
        const Diagnostic *d = &diags->items[i];
        printf("  [%s][%s] L%d:C%d - %s\n    Hint: %s\n",
               d->severity == DIAG_ERROR ? "ERROR" : "WARN",
               d->phase, d->line, d->col, d->message, d->hint);
    }
    printf("\n");

    printf("[7] INTERMEDIATE CODE (TAC)\n");
    for (size_t i = 0; i < tac->count; i++) {
        printf("  %s\n", tac->items[i].text);
    }
    printf("\n");

    if (vm) {
        printf("[8] PROGRAM OUTPUT (Exit Code: %d)\n", vm->exit_code);
        if (vm->runtime_error) {
            printf("  Runtime Error: %s\n", vm->error_msg);
        } else {
            printf("%s\n", vm->output ? vm->output : "");
        }
    }
}

int main(int argc, char **argv) {
    const char *file_path = NULL;
    const char *stdin_data = "";
    int json_mode = 0;
    int use_stdin = 0;
    int run_code = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--json") == 0) json_mode = 1;
        else if (strcmp(argv[i], "--stdin") == 0) use_stdin = 1;
        else if (strcmp(argv[i], "--run") == 0) run_code = 1;
        else if (strcmp(argv[i], "--all") == 0) run_code = 1;
        else if (strcmp(argv[i], "--input") == 0 && i + 1 < argc) stdin_data = argv[++i];
        else file_path = argv[i];
    }

    char *source = NULL;
    if (use_stdin) {
        source = read_stream_all(stdin);
    } else if (file_path) {
        FILE *fp = fopen(file_path, "rb");
        if (!fp) {
            fprintf(stderr, "Error: cannot open file '%s'\n", file_path);
            return 1;
        }
        source = read_stream_all(fp);
        fclose(fp);
    } else {
        fprintf(stderr, "Usage: %s <file.c> [--json] [--run] | --stdin [--json] [--run]\n", argv[0]);
        return 1;
    }

    if (!source) {
        fprintf(stderr, "Error: out of memory reading source.\n");
        return 1;
    }

    DiagList diags;
    TokenList tokens;
    BracketList brackets;
    SymbolTable symtab;
    TACList tac;

    diag_list_init(&diags);
    token_list_init(&tokens);
    bracket_list_init(&brackets);
    symtab_init(&symtab);
    tac_list_init(&tac);

    lex_source(source, &tokens, &diags);

    int syntax_ok = 0;
    ASTNode *ast = parse_program(&tokens, &brackets, &diags, &syntax_ok);

    int semantic_ok = analyze_semantics(ast, &symtab, &diags);

    if (syntax_ok) {
        generate_tac(ast, &tac);
    }

    VMResult vm;
    VMResult *vm_ptr = NULL;
    if (run_code && syntax_ok && diags.error_count == 0) {
        vm_result_init(&vm);
        execute_program(ast, stdin_data, &vm);
        vm_ptr = &vm;
    }

    if (json_mode) {
        print_json_report(stdout, &tokens, &brackets, &diags, &symtab,
                          syntax_ok, semantic_ok, &tac, vm_ptr);
    } else {
        print_text_report(&tokens, &brackets, &diags, &symtab,
                          syntax_ok, semantic_ok, &tac, vm_ptr);
    }

    if (vm_ptr) vm_result_free(&vm);
    ast_free(ast);
    tac_list_free(&tac);
    symtab_free(&symtab);
    bracket_list_free(&brackets);
    token_list_free(&tokens);
    diag_list_free(&diags);
    free(source);
    return 0;
}
