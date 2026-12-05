#ifndef SEMANTIC_H
#define SEMANTIC_H

#include "common.h"
#include "parser.h"
#include "symtab.h"

int analyze_semantics(ASTNode *root, SymbolTable *symtab, DiagList *diags);

#endif
