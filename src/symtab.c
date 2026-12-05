#include "symtab.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void symtab_init(SymbolTable *st) {
    st->items = NULL;
    st->count = 0;
    st->capacity = 0;
}

void symtab_free(SymbolTable *st) {
    free(st->items);
    st->items = NULL;
    st->count = 0;
    st->capacity = 0;
}

int type_size_bytes(const char *type_name) {
    if (!type_name) return 4;
    if (strcmp(type_name, "char") == 0) return 1;
    if (strcmp(type_name, "short") == 0) return 2;
    if (strcmp(type_name, "int") == 0) return 4;
    if (strcmp(type_name, "float") == 0) return 4;
    if (strcmp(type_name, "long") == 0) return 8;
    if (strcmp(type_name, "double") == 0) return 8;
    if (strcmp(type_name, "void") == 0) return 0;
    return 4;
}

Symbol *symtab_lookup(SymbolTable *st, const char *name, const char *scope) {
    /* First search exact scope, then global */
    for (size_t i = 0; i < st->count; i++) {
        if (st->items[i].kind == SYM_VAR &&
            strcmp(st->items[i].name, name) == 0 &&
            strcmp(st->items[i].scope, scope) == 0) {
            return &st->items[i];
        }
    }
    if (strcmp(scope, "global") != 0) {
        for (size_t i = 0; i < st->count; i++) {
            if (st->items[i].kind == SYM_VAR &&
                strcmp(st->items[i].name, name) == 0 &&
                strcmp(st->items[i].scope, "global") == 0) {
                return &st->items[i];
            }
        }
    }
    return NULL;
}

Symbol *symtab_lookup_func(SymbolTable *st, const char *name) {
    for (size_t i = 0; i < st->count; i++) {
        if (st->items[i].kind == SYM_FUNC && strcmp(st->items[i].name, name) == 0) {
            return &st->items[i];
        }
    }
    return NULL;
}

int symtab_insert(SymbolTable *st, const Symbol *sym, DiagList *diags) {
    for (size_t i = 0; i < st->count; i++) {
        if (st->items[i].kind == sym->kind &&
            strcmp(st->items[i].name, sym->name) == 0 &&
            strcmp(st->items[i].scope, sym->scope) == 0) {
            if (diags) {
                char msg[256];
                snprintf(msg, sizeof(msg),
                         "Duplicate declaration of '%s' in scope '%s' (previously declared at line %d).",
                         sym->name, sym->scope, st->items[i].line);
                diag_add(diags, DIAG_ERROR, "Semantic", sym->line, sym->col, msg,
                         "Rename the variable/function or remove the duplicate declaration.");
            }
            return 0;
        }
    }

    if (st->count == st->capacity) {
        size_t new_cap = st->capacity == 0 ? 32 : st->capacity * 2;
        Symbol *tmp = (Symbol *)realloc(st->items, new_cap * sizeof(Symbol));
        if (!tmp) return 0;
        st->items = tmp;
        st->capacity = new_cap;
    }

    st->items[st->count++] = *sym;
    return 1;
}
