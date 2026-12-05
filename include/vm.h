#ifndef VM_H
#define VM_H

#include "common.h"
#include "parser.h"
#include <stddef.h>

typedef struct {
    char *output;
    size_t output_len;
    size_t output_cap;
    int exit_code;
    int runtime_error;
    char error_msg[256];
} VMResult;

void vm_result_init(VMResult *res);
void vm_result_free(VMResult *res);
void execute_program(ASTNode *root, const char *stdin_data, VMResult *res);

#endif
