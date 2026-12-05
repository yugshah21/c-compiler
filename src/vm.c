#include "vm.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_VARS 128
#define MAX_STEPS 100000

typedef enum {
    VAL_INT = 0,
    VAL_FLOAT,
    VAL_STR
} ValKind;

typedef struct {
    ValKind kind;
    double num;
    char str[256];
} Value;

typedef struct {
    char name[64];
    Value val;
} VMVar;

typedef struct {
    VMVar vars[MAX_VARS];
    int count;
} VMFrame;

typedef struct {
    ASTNode *program;
    VMFrame globals;
    VMResult *res;
    const char *stdin_ptr;
    int steps;
    int returned;
    Value ret_val;
} VMState;

void vm_result_init(VMResult *res) {
    res->output = (char *)malloc(256);
    if (res->output) res->output[0] = '\0';
    res->output_len = 0;
    res->output_cap = res->output ? 256 : 0;
    res->exit_code = 0;
    res->runtime_error = 0;
    res->error_msg[0] = '\0';
}

void vm_result_free(VMResult *res) {
    free(res->output);
    res->output = NULL;
    res->output_len = 0;
    res->output_cap = 0;
}

static void vm_append_out(VMResult *res, const char *s) {
    size_t add = strlen(s);
    if (res->output_len + add + 1 > res->output_cap) {
        size_t new_cap = (res->output_cap == 0 ? 256 : res->output_cap * 2) + add;
        char *tmp = (char *)realloc(res->output, new_cap);
        if (!tmp) return;
        res->output = tmp;
        res->output_cap = new_cap;
    }
    memcpy(res->output + res->output_len, s, add);
    res->output_len += add;
    res->output[res->output_len] = '\0';
}

static Value make_int(double v) {
    Value val;
    val.kind = VAL_INT;
    val.num = (double)((long long)v);
    val.str[0] = '\0';
    return val;
}

static Value make_float(double v) {
    Value val;
    val.kind = VAL_FLOAT;
    val.num = v;
    val.str[0] = '\0';
    return val;
}

static VMVar *find_var(VMState *vm, VMFrame *local, const char *name) {
    if (local) {
        for (int i = local->count - 1; i >= 0; i--) {
            if (strcmp(local->vars[i].name, name) == 0) return &local->vars[i];
        }
    }
    for (int i = vm->globals.count - 1; i >= 0; i--) {
        if (strcmp(vm->globals.vars[i].name, name) == 0) return &vm->globals.vars[i];
    }
    return NULL;
}

static void set_var(VMState *vm, VMFrame *local, const char *name, Value v, int create_local) {
    if (!create_local) {
        VMVar *existing = find_var(vm, local, name);
        if (existing) {
            existing->val = v;
            return;
        }
    }
    VMFrame *target = local ? local : &vm->globals;
    if (target->count < MAX_VARS) {
        snprintf(target->vars[target->count].name, 64, "%s", name);
        target->vars[target->count].val = v;
        target->count++;
    }
}

static ASTNode *find_func(ASTNode *prog, const char *name) {
    for (size_t i = 0; i < prog->children.count; i++) {
        ASTNode *n = prog->children.items[i];
        if (n->kind == NODE_FUNC_DECL && n->then_branch && strcmp(n->text, name) == 0) {
            return n;
        }
    }
    return NULL;
}

static void unescape_str(const char *raw, char *out, size_t sz) {
    size_t len = strlen(raw);
    size_t i = (len >= 2 && (raw[0] == '"' || raw[0] == '\'')) ? 1 : 0;
    size_t end = (len >= 2 && (raw[len - 1] == '"' || raw[len - 1] == '\'')) ? len - 1 : len;
    size_t o = 0;
    while (i < end && o + 1 < sz) {
        if (raw[i] == '\\' && i + 1 < end) {
            i++;
            if (raw[i] == 'n') out[o++] = '\n';
            else if (raw[i] == 't') out[o++] = '\t';
            else if (raw[i] == 'r') out[o++] = '\r';
            else if (raw[i] == '0') out[o++] = '\0';
            else out[o++] = raw[i];
        } else {
            out[o++] = raw[i];
        }
        i++;
    }
    out[o] = '\0';
}

static Value eval_expr(VMState *vm, VMFrame *local, ASTNode *node);
static void exec_stmt(VMState *vm, VMFrame *local, ASTNode *node);

static Value call_func(VMState *vm, VMFrame *caller, ASTNode *call_node) {
    if (strcmp(call_node->text, "printf") == 0) {
        if (call_node->children.count == 0) return make_int(0);
        Value fmtv = eval_expr(vm, caller, call_node->children.items[0]);
        const char *fmt = fmtv.str;
        size_t arg_idx = 1;
        char out[1024];
        size_t o = 0;

        for (size_t i = 0; fmt[i] != '\0' && o + 64 < sizeof(out); i++) {
            if (fmt[i] == '%' && fmt[i + 1] != '\0') {
                i++;
                if (fmt[i] == '%') {
                    out[o++] = '%';
                    continue;
                }
                int prec = -1;
                if (fmt[i] == '.' && fmt[i + 1] >= '0' && fmt[i + 1] <= '9') {
                    prec = fmt[i + 1] - '0';
                    i += 2;
                }
                Value av = (arg_idx < call_node->children.count)
                               ? eval_expr(vm, caller, call_node->children.items[arg_idx++])
                               : make_int(0);
                if (fmt[i] == 'd' || fmt[i] == 'i') {
                    o += (size_t)snprintf(out + o, sizeof(out) - o, "%lld", (long long)av.num);
                } else if (fmt[i] == 'f') {
                    if (prec >= 0) {
                        o += (size_t)snprintf(out + o, sizeof(out) - o, "%.*f", prec, av.num);
                    } else {
                        o += (size_t)snprintf(out + o, sizeof(out) - o, "%f", av.num);
                    }
                } else if (fmt[i] == 'c') {
                    out[o++] = (char)((int)av.num);
                } else if (fmt[i] == 's') {
                    o += (size_t)snprintf(out + o, sizeof(out) - o, "%s", av.str);
                } else {
                    out[o++] = '%';
                    out[o++] = fmt[i];
                }
            } else {
                out[o++] = fmt[i];
            }
        }
        out[o] = '\0';
        vm_append_out(vm->res, out);
        return make_int((double)o);
    }

    if (strcmp(call_node->text, "scanf") == 0) {
        if (call_node->children.count == 0) return make_int(0);
        Value fmtv = eval_expr(vm, caller, call_node->children.items[0]);
        const char *fmt = fmtv.str;
        size_t arg_idx = 1;
        int matched = 0;

        for (size_t i = 0; fmt[i] != '\0' && arg_idx < call_node->children.count; i++) {
            if (fmt[i] != '%') continue;
            i++;
            if (fmt[i] == '\0') break;
            if (fmt[i] == '%') continue;

            ASTNode *target_arg = call_node->children.items[arg_idx++];
            const char *var_name = NULL;
            if (target_arg->kind == NODE_UNARY && strcmp(target_arg->text, "&") == 0 &&
                target_arg->left && target_arg->left->kind == NODE_IDENT) {
                var_name = target_arg->left->text;
            } else if (target_arg->kind == NODE_IDENT) {
                var_name = target_arg->text;
            }
            if (!var_name) continue;

            while (vm->stdin_ptr && (*vm->stdin_ptr == ' ' || *vm->stdin_ptr == '\t' ||
                   *vm->stdin_ptr == '\n' || *vm->stdin_ptr == '\r')) {
                vm->stdin_ptr++;
            }

            if (!vm->stdin_ptr || *vm->stdin_ptr == '\0') {
                set_var(vm, caller, var_name, make_int(0), 0);
                char note[128];
                snprintf(note, sizeof(note), "[scanf: no stdin input for '%s', defaulted to 0]\n", var_name);
                vm_append_out(vm->res, note);
                continue;
            }

            if (fmt[i] == 'd' || fmt[i] == 'i') {
                char *endp = NULL;
                long long v = strtoll(vm->stdin_ptr, &endp, 10);
                if (endp != vm->stdin_ptr) {
                    vm->stdin_ptr = endp;
                    set_var(vm, caller, var_name, make_int((double)v), 0);
                    matched++;
                }
            } else if (fmt[i] == 'f' || fmt[i] == 'l') {
                if (fmt[i] == 'l' && fmt[i + 1] == 'f') i++;
                char *endp = NULL;
                double v = strtod(vm->stdin_ptr, &endp);
                if (endp != vm->stdin_ptr) {
                    vm->stdin_ptr = endp;
                    set_var(vm, caller, var_name, make_float(v), 0);
                    matched++;
                }
            } else if (fmt[i] == 'c') {
                char ch = *vm->stdin_ptr++;
                set_var(vm, caller, var_name, make_int((unsigned char)ch), 0);
                matched++;
            } else if (fmt[i] == 's') {
                Value sv;
                sv.kind = VAL_STR;
                sv.num = 0;
                size_t k = 0;
                while (*vm->stdin_ptr && *vm->stdin_ptr != ' ' && *vm->stdin_ptr != '\t' &&
                       *vm->stdin_ptr != '\n' && *vm->stdin_ptr != '\r' && k + 1 < sizeof(sv.str)) {
                    sv.str[k++] = *vm->stdin_ptr++;
                }
                sv.str[k] = '\0';
                set_var(vm, caller, var_name, sv, 0);
                matched++;
            }
        }
        return make_int((double)matched);
    }

    ASTNode *fn = find_func(vm->program, call_node->text);
    if (!fn) {
        vm->res->runtime_error = 1;
        snprintf(vm->res->error_msg, sizeof(vm->res->error_msg),
                 "Runtime error: undefined function '%s'.", call_node->text);
        return make_int(0);
    }

    VMFrame frame;
    frame.count = 0;
    for (size_t i = 0; i < fn->children.count && i < call_node->children.count; i++) {
        Value av = eval_expr(vm, caller, call_node->children.items[i]);
        set_var(vm, &frame, fn->children.items[i]->text, av, 1);
    }

    int prev_ret = vm->returned;
    Value prev_val = vm->ret_val;
    vm->returned = 0;
    vm->ret_val = make_int(0);

    exec_stmt(vm, &frame, fn->then_branch);
    Value result = vm->ret_val;

    vm->returned = prev_ret;
    vm->ret_val = prev_val;
    return result;
}

static Value eval_expr(VMState *vm, VMFrame *local, ASTNode *node) {
    if (!node || vm->res->runtime_error) return make_int(0);
    if (++vm->steps > MAX_STEPS) {
        vm->res->runtime_error = 1;
        snprintf(vm->res->error_msg, sizeof(vm->res->error_msg),
                 "Execution halted: step limit (%d) exceeded (possible infinite loop).", MAX_STEPS);
        return make_int(0);
    }

    switch (node->kind) {
        case NODE_INT_LIT:
            return make_int(strtod(node->text, NULL));
        case NODE_FLOAT_LIT:
            return make_float(strtod(node->text, NULL));
        case NODE_CHAR_LIT: {
            char buf[16];
            unescape_str(node->text, buf, sizeof(buf));
            return make_int((unsigned char)buf[0]);
        }
        case NODE_STRING_LIT: {
            Value v;
            v.kind = VAL_STR;
            v.num = 0;
            unescape_str(node->text, v.str, sizeof(v.str));
            return v;
        }
        case NODE_IDENT: {
            VMVar *var = find_var(vm, local, node->text);
            return var ? var->val : make_int(0);
        }
        case NODE_UNARY: {
            if (strcmp(node->text, "++") == 0 || strcmp(node->text, "--") == 0) {
                double delta = (node->text[0] == '+') ? 1.0 : -1.0;
                if (node->left && node->left->kind == NODE_IDENT) {
                    VMVar *var = find_var(vm, local, node->left->text);
                    if (var) {
                        double old = var->val.num;
                        var->val.num += delta;
                        return strcmp(node->data_type, "post") == 0 ? make_float(old) : var->val;
                    }
                }
                return make_int(0);
            }
            Value v = eval_expr(vm, local, node->left);
            if (strcmp(node->text, "-") == 0) v.num = -v.num;
            else if (strcmp(node->text, "!") == 0) v = make_int(v.num == 0 ? 1 : 0);
            return v;
        }
        case NODE_BINARY: {
            Value l = eval_expr(vm, local, node->left);
            Value r = eval_expr(vm, local, node->right);
            int is_flt = (l.kind == VAL_FLOAT || r.kind == VAL_FLOAT);
            const char *op = node->text;
            if (strcmp(op, "+") == 0) return is_flt ? make_float(l.num + r.num) : make_int(l.num + r.num);
            if (strcmp(op, "-") == 0) return is_flt ? make_float(l.num - r.num) : make_int(l.num - r.num);
            if (strcmp(op, "*") == 0) return is_flt ? make_float(l.num * r.num) : make_int(l.num * r.num);
            if (strcmp(op, "/") == 0) {
                if (r.num == 0) {
                    vm->res->runtime_error = 1;
                    snprintf(vm->res->error_msg, sizeof(vm->res->error_msg), "Runtime error: division by zero.");
                    return make_int(0);
                }
                return is_flt ? make_float(l.num / r.num) : make_int((long long)l.num / (long long)r.num);
            }
            if (strcmp(op, "%") == 0) {
                if ((long long)r.num == 0) return make_int(0);
                return make_int((long long)l.num % (long long)r.num);
            }
            if (strcmp(op, "==") == 0) return make_int(l.num == r.num);
            if (strcmp(op, "!=") == 0) return make_int(l.num != r.num);
            if (strcmp(op, "<") == 0) return make_int(l.num < r.num);
            if (strcmp(op, "<=") == 0) return make_int(l.num <= r.num);
            if (strcmp(op, ">") == 0) return make_int(l.num > r.num);
            if (strcmp(op, ">=") == 0) return make_int(l.num >= r.num);
            if (strcmp(op, "&&") == 0) return make_int(l.num != 0 && r.num != 0);
            if (strcmp(op, "||") == 0) return make_int(l.num != 0 || r.num != 0);
            return make_int(0);
        }
        case NODE_ASSIGN: {
            Value r = eval_expr(vm, local, node->right);
            if (node->left && node->left->kind == NODE_IDENT) {
                VMVar *v = find_var(vm, local, node->left->text);
                Value cur = v ? v->val : make_int(0);
                if (strcmp(node->text, "+=") == 0) r.num = cur.num + r.num;
                else if (strcmp(node->text, "-=") == 0) r.num = cur.num - r.num;
                else if (strcmp(node->text, "*=") == 0) r.num = cur.num * r.num;
                else if (strcmp(node->text, "/=") == 0 && r.num != 0) r.num = cur.num / r.num;
                set_var(vm, local, node->left->text, r, 0);
            }
            return r;
        }
        case NODE_CALL:
            return call_func(vm, local, node);
        default:
            return make_int(0);
    }
}

static void exec_stmt(VMState *vm, VMFrame *local, ASTNode *node) {
    if (!node || vm->returned || vm->res->runtime_error) return;
    if (++vm->steps > MAX_STEPS) {
        vm->res->runtime_error = 1;
        snprintf(vm->res->error_msg, sizeof(vm->res->error_msg),
                 "Execution halted: step limit (%d) exceeded (possible infinite loop).", MAX_STEPS);
        return;
    }

    switch (node->kind) {
        case NODE_BLOCK:
            for (size_t i = 0; i < node->children.count; i++) {
                exec_stmt(vm, local, node->children.items[i]);
                if (vm->returned || vm->res->runtime_error) break;
            }
            break;

        case NODE_VAR_DECL: {
            Value v = node->right ? eval_expr(vm, local, node->right) : make_int(0);
            if (strcmp(node->data_type, "float") == 0 || strcmp(node->data_type, "double") == 0) {
                v.kind = VAL_FLOAT;
            } else if (strcmp(node->data_type, "int") == 0 && v.kind != VAL_STR) {
                v = make_int(v.num);
            }
            set_var(vm, local, node->text, v, 1);
            break;
        }

        case NODE_EXPR_STMT:
            eval_expr(vm, local, node->left);
            break;

        case NODE_IF: {
            Value c = eval_expr(vm, local, node->cond);
            if (c.num != 0) exec_stmt(vm, local, node->then_branch);
            else if (node->else_branch) exec_stmt(vm, local, node->else_branch);
            break;
        }

        case NODE_WHILE:
            while (!vm->returned && !vm->res->runtime_error &&
                   eval_expr(vm, local, node->cond).num != 0) {
                exec_stmt(vm, local, node->then_branch);
            }
            break;

        case NODE_DO_WHILE:
            do {
                exec_stmt(vm, local, node->then_branch);
                if (vm->returned || vm->res->runtime_error) break;
            } while (eval_expr(vm, local, node->cond).num != 0);
            break;

        case NODE_FOR:
            if (node->init) {
                if (node->init->kind == NODE_VAR_DECL || node->init->kind == NODE_BLOCK) {
                    exec_stmt(vm, local, node->init);
                } else {
                    eval_expr(vm, local, node->init);
                }
            }
            while (!vm->returned && !vm->res->runtime_error) {
                if (node->cond && eval_expr(vm, local, node->cond).num == 0) break;
                exec_stmt(vm, local, node->then_branch);
                if (vm->returned || vm->res->runtime_error) break;
                if (node->step) eval_expr(vm, local, node->step);
            }
            break;

        case NODE_RETURN:
            vm->ret_val = node->left ? eval_expr(vm, local, node->left) : make_int(0);
            vm->returned = 1;
            break;

        default:
            break;
    }
}

void execute_program(ASTNode *root, const char *stdin_data, VMResult *res) {
    if (!root) return;
    VMState vm;
    memset(&vm, 0, sizeof(vm));
    vm.program = root;
    vm.res = res;
    vm.stdin_ptr = stdin_data ? stdin_data : "";

    /* Initialize globals */
    for (size_t i = 0; i < root->children.count; i++) {
        ASTNode *top = root->children.items[i];
        if (top->kind != NODE_FUNC_DECL) {
            exec_stmt(&vm, NULL, top);
        }
    }

    ASTNode *main_fn = find_func(root, "main");
    if (!main_fn) {
        res->runtime_error = 1;
        snprintf(res->error_msg, sizeof(res->error_msg),
                 "No 'main()' function found to execute.");
        return;
    }

    VMFrame main_frame;
    main_frame.count = 0;
    exec_stmt(&vm, &main_frame, main_fn->then_branch);
    res->exit_code = (int)vm.ret_val.num;
}
