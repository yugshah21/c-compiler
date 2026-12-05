#ifndef IR_H
#define IR_H

#include "parser.h"
#include <stddef.h>

typedef struct {
    char op[16];
    char arg1[64];
    char arg2[64];
    char result[64];
    char text[160];
} TACInstr;

typedef struct {
    TACInstr *items;
    size_t count;
    size_t capacity;
    int temp_counter;
    int label_counter;
} TACList;

void tac_list_init(TACList *list);
void tac_list_free(TACList *list);
void generate_tac(ASTNode *root, TACList *out_tac);

#endif
