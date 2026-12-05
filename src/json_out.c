#include "json_out.h"

static void print_json_str(FILE *out, const char *s) {
    fputc('"', out);
    if (s) {
        for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
            unsigned char c = *p;
            if (c == '"') fputs("\\\"", out);
            else if (c == '\\') fputs("\\\\", out);
            else if (c == '\n') fputs("\\n", out);
            else if (c == '\r') fputs("\\r", out);
            else if (c == '\t') fputs("\\t", out);
            else if (c < 32) fprintf(out, "\\u%04x", c);
            else fputc(c, out);
        }
    }
    fputc('"', out);
}

void print_json_report(FILE *out,
                       const TokenList *tokens,
                       const BracketList *brackets,
                       const DiagList *diags,
                       const SymbolTable *symtab,
                       int syntax_ok,
                       int semantic_ok,
                       const TACList *tac,
                       const VMResult *vm) {
    fprintf(out, "{\n");

    /* Summary */
    fprintf(out, "  \"summary\": {\n");
    fprintf(out, "    \"totalTokens\": %d,\n", tokens->summary.total_tokens);
    fprintf(out, "    \"keywords\": %d,\n", tokens->summary.keywords);
    fprintf(out, "    \"identifiers\": %d,\n", tokens->summary.identifiers);
    fprintf(out, "    \"operators\": %d,\n", tokens->summary.operators);
    fprintf(out, "    \"constants\": %d,\n", tokens->summary.constants);
    fprintf(out, "    \"stringLiterals\": %d,\n", tokens->summary.string_literals);
    fprintf(out, "    \"charLiterals\": %d,\n", tokens->summary.char_literals);
    fprintf(out, "    \"specialSymbols\": %d,\n", tokens->summary.special_symbols);
    fprintf(out, "    \"preprocessorDirectives\": %d\n", tokens->summary.preprocessor_directives);
    fprintf(out, "  },\n");

    /* Tokens */
    fprintf(out, "  \"tokens\": [\n");
    int first = 1;
    for (size_t i = 0; i < tokens->count; i++) {
        const Token *t = &tokens->items[i];
        if (t->type == TOK_EOF) continue;
        if (!first) fprintf(out, ",\n");
        first = 0;
        fprintf(out, "    {\"lexeme\": ");
        print_json_str(out, t->lexeme);
        fprintf(out, ", \"type\": ");
        print_json_str(out, token_type_name(t->type));
        fprintf(out, ", \"line\": %d, \"col\": %d}", t->line, t->col);
    }
    fprintf(out, "\n  ],\n");

    /* Brackets */
    fprintf(out, "  \"brackets\": [\n");
    for (size_t i = 0; i < brackets->count; i++) {
        const BracketMatch *b = &brackets->items[i];
        char oc[2] = {b->open_char, '\0'};
        char cc[2] = {b->close_char, '\0'};
        if (i > 0) fprintf(out, ",\n");
        fprintf(out, "    {\"open\": ");
        print_json_str(out, oc);
        fprintf(out, ", \"close\": ");
        print_json_str(out, cc);
        fprintf(out, ", \"openLine\": %d, \"openCol\": %d, \"closeLine\": %d, \"closeCol\": %d, \"matched\": %s}",
                b->open_line, b->open_col, b->close_line, b->close_col,
                b->matched ? "true" : "false");
    }
    fprintf(out, "\n  ],\n");

    /* Diagnostics */
    fprintf(out, "  \"errorCount\": %d,\n", diags->error_count);
    fprintf(out, "  \"warningCount\": %d,\n", diags->warning_count);
    fprintf(out, "  \"diagnostics\": [\n");
    for (size_t i = 0; i < diags->count; i++) {
        const Diagnostic *d = &diags->items[i];
        if (i > 0) fprintf(out, ",\n");
        fprintf(out, "    {\"severity\": ");
        print_json_str(out, d->severity == DIAG_ERROR ? "error" : "warning");
        fprintf(out, ", \"phase\": ");
        print_json_str(out, d->phase);
        fprintf(out, ", \"line\": %d, \"col\": %d, \"message\": ", d->line, d->col);
        print_json_str(out, d->message);
        fprintf(out, ", \"hint\": ");
        print_json_str(out, d->hint);
        fprintf(out, "}");
    }
    fprintf(out, "\n  ],\n");

    /* Symbol Table */
    fprintf(out, "  \"symbols\": [\n");
    for (size_t i = 0; i < symtab->count; i++) {
        const Symbol *s = &symtab->items[i];
        if (i > 0) fprintf(out, ",\n");
        fprintf(out, "    {\"name\": ");
        print_json_str(out, s->name);
        fprintf(out, ", \"type\": ");
        print_json_str(out, s->data_type);
        fprintf(out, ", \"scope\": ");
        print_json_str(out, s->scope);
        fprintf(out, ", \"kind\": ");
        print_json_str(out, s->kind == SYM_FUNC ? "function" : "variable");
        fprintf(out, ", \"line\": %d, \"size\": %d, \"initialValue\": ", s->line, s->size_bytes);
        print_json_str(out, s->initial_value);
        fprintf(out, "}");
    }
    fprintf(out, "\n  ],\n");

    /* Phase statuses */
    fprintf(out, "  \"syntaxOk\": %s,\n", syntax_ok ? "true" : "false");
    fprintf(out, "  \"semanticOk\": %s,\n", semantic_ok ? "true" : "false");

    /* TAC */
    fprintf(out, "  \"tac\": [\n");
    for (size_t i = 0; i < tac->count; i++) {
        if (i > 0) fprintf(out, ",\n");
        fprintf(out, "    ");
        print_json_str(out, tac->items[i].text);
    }
    fprintf(out, "\n  ],\n");

    /* Execution Output */
    fprintf(out, "  \"execution\": {\n");
    fprintf(out, "    \"ran\": %s,\n", vm ? "true" : "false");
    fprintf(out, "    \"exitCode\": %d,\n", vm ? vm->exit_code : 0);
    fprintf(out, "    \"runtimeError\": %s,\n", (vm && vm->runtime_error) ? "true" : "false");
    fprintf(out, "    \"errorMessage\": ");
    print_json_str(out, vm ? vm->error_msg : "");
    fprintf(out, ",\n    \"output\": ");
    print_json_str(out, (vm && vm->output) ? vm->output : "");
    fprintf(out, "\n  }\n");

    fprintf(out, "}\n");
}
