#ifndef SYMTAB_H
#define SYMTAB_H

#include "common.h"
#include <stddef.h>

typedef enum {
    SYM_VAR = 0,
    SYM_FUNC = 1
} SymbolKind;

typedef struct {
    char name[64];
    char data_type[32];
    char scope[64];
    SymbolKind kind;
    int line;
    int col;
    int size_bytes;
    char initial_value[64];
    int param_count;
    char param_types[8][32];
} Symbol;

typedef struct {
    Symbol *items;
    size_t count;
    size_t capacity;
} SymbolTable;

void symtab_init(SymbolTable *st);
void symtab_free(SymbolTable *st);
int type_size_bytes(const char *type_name);
Symbol *symtab_lookup(SymbolTable *st, const char *name, const char *scope);
Symbol *symtab_lookup_func(SymbolTable *st, const char *name);
int symtab_insert(SymbolTable *st, const Symbol *sym, DiagList *diags);

#endif
