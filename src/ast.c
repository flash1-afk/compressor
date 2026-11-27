#include "ast.h"

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

Node *program_node = NULL;
int error_count = 0;
const char *source_path = "";

char *xstrdup(const char *s) {
    size_t n = strlen(s) + 1;
    char *p = malloc(n);
    if (!p) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    memcpy(p, s, n);
    return p;
}

Node *new_node(NodeKind kind, int line) {
    Node *n = calloc(1, sizeof(*n));
    if (!n) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    n->kind = kind;
    n->line = line;
    return n;
}

Node *append_node(Node *list, Node *item) {
    if (!item) {
        return list;
    }
    if (!list) {
        return item;
    }
    Node *p = list;
    while (p->next) {
        p = p->next;
    }
    p->next = item;
    return list;
}

Node *make_num(long long value, int line) {
    Node *n = new_node(N_NUM, line);
    n->num = value;
    n->type.kind = TY_W;
    return n;
}

Node *make_var(char *name, int line) {
    Node *n = new_node(N_VAR, line);
    n->name = name;
    return n;
}

Node *make_index(char *name, Node *index, int line) {
    Node *n = new_node(N_INDEX, line);
    n->name = name;
    n->a = index;
    return n;
}

Node *make_call(char *name, Node *args, int line) {
    Node *n = new_node(N_CALL, line);
    n->name = name;
    n->a = args;
    return n;
}

Node *make_row(Node *values, int line) {
    Node *n = new_node(N_ROW, line);
    n->a = values;
    return n;
}

Node *make_bin(int op, Node *lhs, Node *rhs, int line) {
    Node *n = new_node(N_BIN, line);
    n->op = op;
    n->a = lhs;
    n->b = rhs;
    return n;
}

Node *make_unary(int op, Node *expr, int line) {
    Node *n = new_node(N_UNARY, line);
    n->op = op;
    n->a = expr;
    return n;
}

Node *make_decl(Node *extras, TypeKind kind, Node *size, int line) {
    Node *n = new_node(N_DECL, line);
    n->extra = extras;
    n->type.kind = kind;
    n->a = size;
    return n;
}

Node *make_assign(Node *index, Node *rhs, int line) {
    Node *n = new_node(N_ASSIGN, line);
    n->a = index;
    n->b = rhs;
    return n;
}

Node *make_if(Node *cond, Node *then_s, Node *else_s, int line) {
    Node *n = new_node(N_IF, line);
    n->a = cond;
    n->b = then_s;
    n->c = else_s;
    return n;
}

Node *make_while(Node *cond, Node *body, int line) {
    Node *n = new_node(N_WHILE, line);
    n->a = cond;
    n->b = body;
    return n;
}

Node *make_for(char *name, Node *start, Node *end, Node *body, int line) {
    Node *n = new_node(N_FOR, line);
    n->name = name;
    n->a = start;
    n->b = end;
    n->c = body;
    return n;
}

Node *make_step(NodeKind kind, char *name, int line) {
    Node *n = new_node(kind, line);
    n->name = name;
    return n;
}

Node *make_return(Node *expr, int line) {
    Node *n = new_node(N_RETURN, line);
    n->a = expr;
    return n;
}

Node *make_print(Node *expr, int line) {
    Node *n = new_node(N_PRINT, line);
    n->a = expr;
    return n;
}

Node *make_param(char *name, TypeKind kind, int is_array, int line) {
    Node *n = new_node(N_PARAM, line);
    n->name = name;
    n->type.kind = kind;
    n->type.arr = is_array ? -1 : 0;
    return n;
}

Node *make_func(char *name, Node *params, int explicit_ret, TypeKind ret, Node *body, int line) {
    Node *n = new_node(N_FUNC, line);
    n->name = name;
    n->a = params;
    n->b = body;
    n->num = explicit_ret;
    n->type.kind = explicit_ret ? ret : TY_NONE;
    return n;
}

void comp_error(int line, const char *fmt, ...) {
    va_list ap;
    error_count++;
    if (source_path && source_path[0]) {
        fprintf(stderr, "%s:", source_path);
    }
    if (line > 0) {
        fprintf(stderr, "%d:", line);
    }
    fprintf(stderr, " error: ");
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
}

const char *type_name(TypeKind kind) {
    switch (kind) {
    case TY_B:
        return "b";
    case TY_H:
        return "h";
    case TY_W:
        return "w";
    case TY_VOID:
        return "no result";
    default:
        return "value";
    }
}
