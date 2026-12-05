#ifndef JSON_OUT_H
#define JSON_OUT_H

#include "common.h"
#include "lexer.h"
#include "parser.h"
#include "symtab.h"
#include "ir.h"
#include "vm.h"
#include <stdio.h>

void print_json_report(FILE *out,
                       const TokenList *tokens,
                       const BracketList *brackets,
                       const DiagList *diags,
                       const SymbolTable *symtab,
                       int syntax_ok,
                       int semantic_ok,
                       const TACList *tac,
                       const VMResult *vm);

#endif
