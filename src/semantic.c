#include "semantic.h"
#include <stdio.h>
#include <string.h>

static void format_init_val(ASTNode *expr, char *buf, size_t sz) {
    if (!expr) {
        snprintf(buf, sz, "-");
        return;
    }
    if (expr->kind == NODE_INT_LIT || expr->kind == NODE_FLOAT_LIT ||
        expr->kind == NODE_STRING_LIT || expr->kind == NODE_CHAR_LIT ||
        expr->kind == NODE_IDENT) {
        snprintf(buf, sz, "%s", expr->text);
        return;
    }
    snprintf(buf, sz, "<expr>");
}

static const char *infer_expr_type(ASTNode *expr, SymbolTable *st, const char *scope,
                                   DiagList *diags, int *had_err) {
    if (!expr) return "void";
    switch (expr->kind) {
        case NODE_INT_LIT: return "int";
        case NODE_FLOAT_LIT: return "float";
        case NODE_CHAR_LIT: return "char";
        case NODE_STRING_LIT: return "char*";
        case NODE_IDENT: {
            Symbol *s = symtab_lookup(st, expr->text, scope);
            if (!s) {
                char msg[256];
                snprintf(msg, sizeof(msg), "Undeclared variable '%s' used in scope '%s'.",
                         expr->text, scope);
                diag_add(diags, DIAG_ERROR, "Semantic", expr->line, expr->col, msg,
                         "Declare the variable with a type (e.g., int) before using it.");
                *had_err = 1;
                return "int";
            }
            return s->data_type;
        }
        case NODE_UNARY:
            return infer_expr_type(expr->left, st, scope, diags, had_err);
        case NODE_BINARY: {
            const char *lt = infer_expr_type(expr->left, st, scope, diags, had_err);
            const char *rt = infer_expr_type(expr->right, st, scope, diags, had_err);
            if (strcmp(expr->text, "==") == 0 || strcmp(expr->text, "!=") == 0 ||
                strcmp(expr->text, "<") == 0 || strcmp(expr->text, "<=") == 0 ||
                strcmp(expr->text, ">") == 0 || strcmp(expr->text, ">=") == 0 ||
                strcmp(expr->text, "&&") == 0 || strcmp(expr->text, "||") == 0) {
                return "int";
            }
            if (strcmp(lt, "double") == 0 || strcmp(rt, "double") == 0) return "double";
            if (strcmp(lt, "float") == 0 || strcmp(rt, "float") == 0) return "float";
            return "int";
        }
        case NODE_ASSIGN: {
            const char *lt = infer_expr_type(expr->left, st, scope, diags, had_err);
            const char *rt = infer_expr_type(expr->right, st, scope, diags, had_err);
            if (strcmp(lt, "int") == 0 && (strcmp(rt, "float") == 0 || strcmp(rt, "double") == 0)) {
                diag_add(diags, DIAG_WARNING, "Semantic", expr->line, expr->col,
                         "Implicit narrowing conversion from floating-point to 'int'.",
                         "Cast explicitly or change the target variable type to 'float'/'double'.");
            } else if ((strcmp(lt, "int") == 0 || strcmp(lt, "float") == 0) && strcmp(rt, "char*") == 0) {
                diag_add(diags, DIAG_ERROR, "Semantic", expr->line, expr->col,
                         "Type mismatch: cannot assign string literal to numeric variable.",
                         "Use a numeric value or declare the variable as 'char*'.");
                *had_err = 1;
            }
            return lt;
        }
        case NODE_CALL: {
            if (strcmp(expr->text, "printf") == 0 || strcmp(expr->text, "scanf") == 0) {
                for (size_t i = 0; i < expr->children.count; i++) {
                    infer_expr_type(expr->children.items[i], st, scope, diags, had_err);
                }
                return "int";
            }
            Symbol *fn = symtab_lookup_func(st, expr->text);
            if (!fn) {
                char msg[256];
                snprintf(msg, sizeof(msg), "Call to undeclared function '%s'.", expr->text);
                diag_add(diags, DIAG_ERROR, "Semantic", expr->line, expr->col, msg,
                         "Define or declare the function before calling it.");
                *had_err = 1;
                return "int";
            }
            if ((int)expr->children.count != fn->param_count) {
                char msg[256];
                snprintf(msg, sizeof(msg),
                         "Function '%s' expects %d argument(s), but %zu provided.",
                         expr->text, fn->param_count, expr->children.count);
                diag_add(diags, DIAG_ERROR, "Semantic", expr->line, expr->col, msg,
                         "Pass the exact number of arguments matching the function definition.");
                *had_err = 1;
            }
            for (size_t i = 0; i < expr->children.count; i++) {
                const char *at = infer_expr_type(expr->children.items[i], st, scope, diags, had_err);
                if ((int)i < fn->param_count && strcmp(fn->param_types[i], "int") == 0 && strcmp(at, "char*") == 0) {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "Argument %zu type mismatch in call to '%s': expected '%s', got '%s'.",
                             i + 1, expr->text, fn->param_types[i], at);
                    diag_add(diags, DIAG_ERROR, "Semantic", expr->line, expr->col, msg,
                             "Ensure argument types match the function parameters.");
                    *had_err = 1;
                }
            }
            return fn->data_type;
        }
        default:
            return "void";
    }
}

static void check_stmt(ASTNode *node, SymbolTable *st, const char *scope,
                       const char *func_ret_type, DiagList *diags, int *had_err) {
    if (!node) return;

    switch (node->kind) {
        case NODE_BLOCK:
            for (size_t i = 0; i < node->children.count; i++) {
                check_stmt(node->children.items[i], st, scope, func_ret_type, diags, had_err);
            }
            break;

        case NODE_VAR_DECL: {
            Symbol s;
            memset(&s, 0, sizeof(s));
            snprintf(s.name, sizeof(s.name), "%s", node->text);
            snprintf(s.data_type, sizeof(s.data_type), "%s", node->data_type);
            snprintf(s.scope, sizeof(s.scope), "%s", scope);
            s.kind = SYM_VAR;
            s.line = node->line;
            s.col = node->col;
            s.size_bytes = type_size_bytes(node->data_type);
            format_init_val(node->right, s.initial_value, sizeof(s.initial_value));

            if (node->right) {
                const char *rt = infer_expr_type(node->right, st, scope, diags, had_err);
                if (strcmp(node->data_type, "int") == 0 &&
                    (strcmp(rt, "float") == 0 || strcmp(rt, "double") == 0)) {
                    diag_add(diags, DIAG_WARNING, "Semantic", node->line, node->col,
                             "Initializing 'int' with a floating-point value may lose precision.",
                             "Change the variable type to 'float' or 'double', or use an integer.");
                } else if ((strcmp(node->data_type, "int") == 0 || strcmp(node->data_type, "float") == 0) &&
                           strcmp(rt, "char*") == 0) {
                    diag_add(diags, DIAG_ERROR, "Semantic", node->line, node->col,
                             "Type mismatch: cannot initialize numeric variable with a string.",
                             "Use a number or change the type to 'char*'.");
                    *had_err = 1;
                }
            }

            if (!symtab_insert(st, &s, diags)) {
                *had_err = 1;
            }
            break;
        }

        case NODE_EXPR_STMT:
            infer_expr_type(node->left, st, scope, diags, had_err);
            break;

        case NODE_IF:
            infer_expr_type(node->cond, st, scope, diags, had_err);
            check_stmt(node->then_branch, st, scope, func_ret_type, diags, had_err);
            check_stmt(node->else_branch, st, scope, func_ret_type, diags, had_err);
            break;

        case NODE_WHILE:
        case NODE_DO_WHILE:
            infer_expr_type(node->cond, st, scope, diags, had_err);
            check_stmt(node->then_branch, st, scope, func_ret_type, diags, had_err);
            break;

        case NODE_FOR:
            check_stmt(node->init, st, scope, func_ret_type, diags, had_err);
            if (node->init && node->init->kind != NODE_VAR_DECL && node->init->kind != NODE_BLOCK) {
                infer_expr_type(node->init, st, scope, diags, had_err);
            }
            infer_expr_type(node->cond, st, scope, diags, had_err);
            infer_expr_type(node->step, st, scope, diags, had_err);
            check_stmt(node->then_branch, st, scope, func_ret_type, diags, had_err);
            break;

        case NODE_RETURN:
            if (strcmp(func_ret_type, "void") == 0 && node->left != NULL) {
                diag_add(diags, DIAG_ERROR, "Semantic", node->line, node->col,
                         "Void function should not return a value.",
                         "Remove the return expression or change the function return type.");
                *had_err = 1;
            } else if (strcmp(func_ret_type, "void") != 0 && node->left == NULL) {
                diag_add(diags, DIAG_WARNING, "Semantic", node->line, node->col,
                         "Non-void function returns without a value.",
                         "Return a value matching the function's return type.");
            } else if (node->left != NULL) {
                const char *rt = infer_expr_type(node->left, st, scope, diags, had_err);
                if (strcmp(func_ret_type, "int") == 0 && strcmp(rt, "char*") == 0) {
                    diag_add(diags, DIAG_ERROR, "Semantic", node->line, node->col,
                             "Invalid return type: expected 'int', got 'char*'.",
                             "Return an integer expression.");
                    *had_err = 1;
                }
            }
            break;

        default:
            break;
    }
}

int analyze_semantics(ASTNode *root, SymbolTable *symtab, DiagList *diags) {
    int had_err = 0;
    if (!root) return 0;

    for (size_t i = 0; i < root->children.count; i++) {
        ASTNode *top = root->children.items[i];
        if (top->kind == NODE_FUNC_DECL) {
            Symbol fn;
            memset(&fn, 0, sizeof(fn));
            snprintf(fn.name, sizeof(fn.name), "%s", top->text);
            snprintf(fn.data_type, sizeof(fn.data_type), "%s", top->data_type);
            snprintf(fn.scope, sizeof(fn.scope), "global");
            fn.kind = SYM_FUNC;
            fn.line = top->line;
            fn.col = top->col;
            fn.size_bytes = 0;
            snprintf(fn.initial_value, sizeof(fn.initial_value), "func()");
            fn.param_count = (int)(top->children.count < 8 ? top->children.count : 8);
            for (int p = 0; p < fn.param_count; p++) {
                snprintf(fn.param_types[p], sizeof(fn.param_types[p]), "%s",
                         top->children.items[p]->data_type);
            }
            if (!symtab_insert(symtab, &fn, diags)) {
                had_err = 1;
            }

            /* Insert parameters into function scope */
            for (size_t p = 0; p < top->children.count; p++) {
                ASTNode *param = top->children.items[p];
                Symbol ps;
                memset(&ps, 0, sizeof(ps));
                snprintf(ps.name, sizeof(ps.name), "%s", param->text);
                snprintf(ps.data_type, sizeof(ps.data_type), "%s", param->data_type);
                snprintf(ps.scope, sizeof(ps.scope), "%s", top->text);
                ps.kind = SYM_VAR;
                ps.line = param->line;
                ps.col = param->col;
                ps.size_bytes = type_size_bytes(param->data_type);
                snprintf(ps.initial_value, sizeof(ps.initial_value), "<param>");
                if (!symtab_insert(symtab, &ps, diags)) {
                    had_err = 1;
                }
            }

            if (top->then_branch) {
                check_stmt(top->then_branch, symtab, top->text, top->data_type, diags, &had_err);
            }
        } else {
            check_stmt(top, symtab, "global", "void", diags, &had_err);
        }
    }

    return !had_err;
}
