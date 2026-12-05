#include "ir.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void tac_list_init(TACList *list) {
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
    list->temp_counter = 0;
    list->label_counter = 0;
}

void tac_list_free(TACList *list) {
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
    list->temp_counter = 0;
    list->label_counter = 0;
}

static void emit_tac(TACList *list, const char *op, const char *arg1,
                     const char *arg2, const char *res, const char *text) {
    if (list->count == list->capacity) {
        size_t new_cap = list->capacity == 0 ? 32 : list->capacity * 2;
        TACInstr *tmp = (TACInstr *)realloc(list->items, new_cap * sizeof(TACInstr));
        if (!tmp) return;
        list->items = tmp;
        list->capacity = new_cap;
    }
    TACInstr *ins = &list->items[list->count++];
    snprintf(ins->op, sizeof(ins->op), "%s", op ? op : "");
    snprintf(ins->arg1, sizeof(ins->arg1), "%s", arg1 ? arg1 : "");
    snprintf(ins->arg2, sizeof(ins->arg2), "%s", arg2 ? arg2 : "");
    snprintf(ins->result, sizeof(ins->result), "%s", res ? res : "");
    snprintf(ins->text, sizeof(ins->text), "%s", text ? text : "");
}

static void new_temp(TACList *list, char *buf, size_t sz) {
    snprintf(buf, sz, "t%d", ++list->temp_counter);
}

static void new_label(TACList *list, char *buf, size_t sz) {
    snprintf(buf, sz, "L%d", ++list->label_counter);
}

static void gen_expr(ASTNode *node, TACList *tac, char *out, size_t out_sz) {
    if (!node) {
        snprintf(out, out_sz, "0");
        return;
    }

    switch (node->kind) {
        case NODE_INT_LIT:
        case NODE_FLOAT_LIT:
        case NODE_STRING_LIT:
        case NODE_CHAR_LIT:
        case NODE_IDENT:
            snprintf(out, out_sz, "%s", node->text);
            return;

        case NODE_UNARY: {
            char operand[64];
            gen_expr(node->left, tac, operand, sizeof(operand));
            if (strcmp(node->text, "++") == 0 || strcmp(node->text, "--") == 0) {
                const char *arith = (node->text[0] == '+') ? "+" : "-";
                char line[160];
                snprintf(line, sizeof(line), "%s = %s %s 1", operand, operand, arith);
                emit_tac(tac, arith, operand, "1", operand, line);
                snprintf(out, out_sz, "%s", operand);
            } else {
                new_temp(tac, out, out_sz);
                char line[160];
                snprintf(line, sizeof(line), "%s = %s%s", out, node->text, operand);
                emit_tac(tac, node->text, operand, "", out, line);
            }
            return;
        }

        case NODE_BINARY: {
            char l[64], r[64];
            gen_expr(node->left, tac, l, sizeof(l));
            gen_expr(node->right, tac, r, sizeof(r));
            new_temp(tac, out, out_sz);
            char line[160];
            snprintf(line, sizeof(line), "%s = %s %s %s", out, l, node->text, r);
            emit_tac(tac, node->text, l, r, out, line);
            return;
        }

        case NODE_ASSIGN: {
            char rhs[64];
            gen_expr(node->right, tac, rhs, sizeof(rhs));
            const char *lhs = (node->left && node->left->text[0]) ? node->left->text : "_";
            if (strcmp(node->text, "=") == 0) {
                char line[160];
                snprintf(line, sizeof(line), "%s = %s", lhs, rhs);
                emit_tac(tac, "=", rhs, "", lhs, line);
            } else {
                char op[4] = {node->text[0], '\0', '\0', '\0'};
                char tmp[64];
                new_temp(tac, tmp, sizeof(tmp));
                char line1[160], line2[160];
                snprintf(line1, sizeof(line1), "%s = %s %s %s", tmp, lhs, op, rhs);
                emit_tac(tac, op, lhs, rhs, tmp, line1);
                snprintf(line2, sizeof(line2), "%s = %s", lhs, tmp);
                emit_tac(tac, "=", tmp, "", lhs, line2);
            }
            snprintf(out, out_sz, "%s", lhs);
            return;
        }

        case NODE_CALL: {
            for (size_t i = 0; i < node->children.count; i++) {
                char arg[64];
                gen_expr(node->children.items[i], tac, arg, sizeof(arg));
                char line[160];
                snprintf(line, sizeof(line), "param %s", arg);
                emit_tac(tac, "param", arg, "", "", line);
            }
            new_temp(tac, out, out_sz);
            char count_str[16];
            snprintf(count_str, sizeof(count_str), "%zu", node->children.count);
            char line[160];
            snprintf(line, sizeof(line), "%s = call %s, %s", out, node->text, count_str);
            emit_tac(tac, "call", node->text, count_str, out, line);
            return;
        }

        default:
            snprintf(out, out_sz, "0");
            return;
    }
}

static void gen_stmt(ASTNode *node, TACList *tac) {
    if (!node) return;

    switch (node->kind) {
        case NODE_BLOCK:
            for (size_t i = 0; i < node->children.count; i++) {
                gen_stmt(node->children.items[i], tac);
            }
            break;

        case NODE_VAR_DECL:
            if (node->right) {
                char rhs[64];
                gen_expr(node->right, tac, rhs, sizeof(rhs));
                char line[160];
                snprintf(line, sizeof(line), "%s = %s", node->text, rhs);
                emit_tac(tac, "=", rhs, "", node->text, line);
            }
            break;

        case NODE_EXPR_STMT: {
            char dummy[64];
            gen_expr(node->left, tac, dummy, sizeof(dummy));
            break;
        }

        case NODE_RETURN:
            if (node->left) {
                char val[64];
                gen_expr(node->left, tac, val, sizeof(val));
                char line[160];
                snprintf(line, sizeof(line), "return %s", val);
                emit_tac(tac, "return", val, "", "", line);
            } else {
                emit_tac(tac, "return", "", "", "", "return");
            }
            break;

        case NODE_IF: {
            char cond[64], l_else[32], l_end[32];
            new_label(tac, l_else, sizeof(l_else));
            new_label(tac, l_end, sizeof(l_end));
            gen_expr(node->cond, tac, cond, sizeof(cond));
            char line[160];
            snprintf(line, sizeof(line), "ifFalse %s goto %s", cond,
                     node->else_branch ? l_else : l_end);
            emit_tac(tac, "ifFalse", cond, "", node->else_branch ? l_else : l_end, line);
            gen_stmt(node->then_branch, tac);
            if (node->else_branch) {
                snprintf(line, sizeof(line), "goto %s", l_end);
                emit_tac(tac, "goto", "", "", l_end, line);
                snprintf(line, sizeof(line), "%s:", l_else);
                emit_tac(tac, "label", "", "", l_else, line);
                gen_stmt(node->else_branch, tac);
            }
            snprintf(line, sizeof(line), "%s:", l_end);
            emit_tac(tac, "label", "", "", l_end, line);
            break;
        }

        case NODE_WHILE: {
            char l_start[32], l_end[32], cond[64], line[160];
            new_label(tac, l_start, sizeof(l_start));
            new_label(tac, l_end, sizeof(l_end));
            snprintf(line, sizeof(line), "%s:", l_start);
            emit_tac(tac, "label", "", "", l_start, line);
            gen_expr(node->cond, tac, cond, sizeof(cond));
            snprintf(line, sizeof(line), "ifFalse %s goto %s", cond, l_end);
            emit_tac(tac, "ifFalse", cond, "", l_end, line);
            gen_stmt(node->then_branch, tac);
            snprintf(line, sizeof(line), "goto %s", l_start);
            emit_tac(tac, "goto", "", "", l_start, line);
            snprintf(line, sizeof(line), "%s:", l_end);
            emit_tac(tac, "label", "", "", l_end, line);
            break;
        }

        case NODE_DO_WHILE: {
            char l_start[32], cond[64], line[160];
            new_label(tac, l_start, sizeof(l_start));
            snprintf(line, sizeof(line), "%s:", l_start);
            emit_tac(tac, "label", "", "", l_start, line);
            gen_stmt(node->then_branch, tac);
            gen_expr(node->cond, tac, cond, sizeof(cond));
            snprintf(line, sizeof(line), "ifTrue %s goto %s", cond, l_start);
            emit_tac(tac, "ifTrue", cond, "", l_start, line);
            break;
        }

        case NODE_FOR: {
            char l_start[32], l_end[32], cond[64], dummy[64], line[160];
            new_label(tac, l_start, sizeof(l_start));
            new_label(tac, l_end, sizeof(l_end));
            if (node->init) {
                if (node->init->kind == NODE_VAR_DECL || node->init->kind == NODE_BLOCK) {
                    gen_stmt(node->init, tac);
                } else {
                    gen_expr(node->init, tac, dummy, sizeof(dummy));
                }
            }
            snprintf(line, sizeof(line), "%s:", l_start);
            emit_tac(tac, "label", "", "", l_start, line);
            if (node->cond) {
                gen_expr(node->cond, tac, cond, sizeof(cond));
                snprintf(line, sizeof(line), "ifFalse %s goto %s", cond, l_end);
                emit_tac(tac, "ifFalse", cond, "", l_end, line);
            }
            gen_stmt(node->then_branch, tac);
            if (node->step) {
                gen_expr(node->step, tac, dummy, sizeof(dummy));
            }
            snprintf(line, sizeof(line), "goto %s", l_start);
            emit_tac(tac, "goto", "", "", l_start, line);
            snprintf(line, sizeof(line), "%s:", l_end);
            emit_tac(tac, "label", "", "", l_end, line);
            break;
        }

        default:
            break;
    }
}

void generate_tac(ASTNode *root, TACList *out_tac) {
    if (!root) return;
    for (size_t i = 0; i < root->children.count; i++) {
        ASTNode *top = root->children.items[i];
        if (top->kind == NODE_FUNC_DECL) {
            if (top->then_branch) {
                char line[160];
                snprintf(line, sizeof(line), "func %s:", top->text);
                emit_tac(out_tac, "func", top->text, "", "", line);
                gen_stmt(top->then_branch, out_tac);
                snprintf(line, sizeof(line), "endfunc %s", top->text);
                emit_tac(out_tac, "endfunc", top->text, "", "", line);
            }
        } else {
            gen_stmt(top, out_tac);
        }
    }
}
