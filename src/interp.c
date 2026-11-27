#include "interp.h"

#include "sem.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A call this deep is a runaway recursion, and the host stack would give out
   before the program did. */
#define MAX_DEPTH 5000

typedef struct Value {
    long long num;
    TypeKind kind;
} Value;

/* One variable of one call. A scalar uses num. An array uses data and len, and
   owns the storage only when this frame is the one that declared it. */
typedef struct Cell {
    long long num;
    long long *data;
    long long len;
    int owned;
} Cell;

typedef struct Frame {
    Func *fn;
    Cell *cells;
} Frame;

typedef enum Flow { FLOW_NEXT, FLOW_RET } Flow;

static int depth = 0;

static void die(int line, const char *fmt, ...) {
    va_list ap;
    fflush(stdout);
    if (source_path && source_path[0]) {
        fprintf(stderr, "%s:", source_path);
    }
    if (line > 0) {
        fprintf(stderr, "%d:", line);
    }
    fprintf(stderr, " runtime error: ");
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(1);
}

static void *xalloc(size_t count, size_t size) {
    void *p = calloc(count ? count : 1, size);
    if (!p) {
        fflush(stdout);
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    return p;
}

static int rank_of(TypeKind kind) {
    switch (kind) {
    case TY_B:
        return 8;
    case TY_H:
        return 16;
    default:
        return 32;
    }
}

static TypeKind wider(TypeKind a, TypeKind b) {
    return rank_of(a) >= rank_of(b) ? a : b;
}

/* Keeps a value inside its width, wrapping the way the compiled code wraps. */
static long long narrow(long long v, TypeKind kind) {
    uint64_t bits = (uint64_t)v;
    if (kind == TY_B) {
        return (long long)(int8_t)(uint8_t)bits;
    }
    if (kind == TY_H) {
        return (long long)(int16_t)(uint16_t)bits;
    }
    return (long long)(int32_t)(uint32_t)bits;
}

static Value value_of(long long num, TypeKind kind) {
    Value v;
    v.kind = kind;
    v.num = narrow(num, kind);
    return v;
}

static Value cast_to(Value v, TypeKind kind) {
    return value_of(v.num, kind);
}

static int truthy(Value v) {
    return narrow(v.num, TY_W) != 0;
}

static Symbol *find_sym(Func *f, const char *name) {
    for (Symbol *s = f->locals; s; s = s->next) {
        if (strcmp(s->name, name) == 0) {
            return s;
        }
    }
    return NULL;
}

static Func *find_func(const char *name) {
    for (Func *f = sem_funcs(); f; f = f->next) {
        if (strcmp(f->name, name) == 0) {
            return f;
        }
    }
    return NULL;
}

/* main hands its result to the shell, so it is always a word. */
static TypeKind result_kind(Func *f) {
    if (strcmp(f->name, "main") == 0) {
        return TY_W;
    }
    if (f->ret.kind == TY_VOID || f->ret.kind == TY_NONE) {
        return TY_VOID;
    }
    return f->ret.kind;
}

static Symbol *need_sym(Frame *fr, const char *name, int line) {
    Symbol *s = find_sym(fr->fn, name);
    if (!s) {
        die(line, "no variable named '%s'", name);
    }
    return s;
}

static long long *elem_ptr(Frame *fr, Symbol *s, long long index, int line) {
    Cell *c = &fr->cells[s->slot];
    if (!c->data) {
        die(line, "'%s' is not an array", s->name);
    }
    if (index < 0 || index >= c->len) {
        die(line, "index %lld is outside '%s', which holds %lld value%s", index, s->name, c->len,
            c->len == 1 ? "" : "s");
    }
    return &c->data[index];
}

static Value eval(Node *e, Frame *fr);
static Flow exec_list(Node *s, Frame *fr, Value *out);

static Value arith(int op, Value left, Value right, int line) {
    TypeKind kind = wider(left.kind, right.kind);
    long long a = narrow(left.num, kind);
    long long b = narrow(right.num, kind);
    if (op == OP_DIV || op == OP_MOD) {
        if (b == 0) {
            die(line, op == OP_DIV ? "division by zero" : "remainder by zero");
        }
        /* The most negative value over -1 overflows, so wrap that pair by hand. */
        if (b == -1) {
            return value_of(op == OP_DIV ? (long long)(0 - (uint64_t)a) : 0, kind);
        }
        return value_of(op == OP_DIV ? a / b : a % b, kind);
    }
    uint64_t x = (uint64_t)a;
    uint64_t y = (uint64_t)b;
    uint64_t r;
    switch (op) {
    case OP_SUB:
        r = x - y;
        break;
    case OP_MUL:
        r = x * y;
        break;
    default:
        r = x + y;
        break;
    }
    return value_of((long long)r, kind);
}

static Value compare(int op, Value left, Value right) {
    TypeKind kind = wider(left.kind, right.kind);
    long long a = narrow(left.num, kind);
    long long b = narrow(right.num, kind);
    int yes;
    switch (op) {
    case OP_LT:
        yes = a < b;
        break;
    case OP_GT:
        yes = a > b;
        break;
    case OP_LE:
        yes = a <= b;
        break;
    case OP_GE:
        yes = a >= b;
        break;
    case OP_EQ:
        yes = a == b;
        break;
    default:
        yes = a != b;
        break;
    }
    return value_of(yes, TY_W);
}

static Cell *new_frame(Func *f) {
    Cell *cells = xalloc((size_t)(f->nslots > 0 ? f->nslots : 1), sizeof(Cell));
    for (Symbol *s = f->locals; s; s = s->next) {
        if (s->is_param || s->type.arr <= 0) {
            continue;
        }
        cells[s->slot].data = xalloc((size_t)s->type.arr, sizeof(long long));
        cells[s->slot].len = s->type.arr;
        cells[s->slot].owned = 1;
    }
    return cells;
}

static void drop_frame(Func *f, Cell *cells) {
    for (int i = 0; i < f->nslots; i++) {
        if (cells[i].owned) {
            free(cells[i].data);
        }
    }
    free(cells);
}

static Value call(Node *site, Frame *caller) {
    Func *f = find_func(site->name);
    if (!f) {
        die(site->line, "no function named '%s'", site->name);
    }
    if (++depth > MAX_DEPTH) {
        die(site->line, "'%s' is %d calls deep, so the recursion does not stop", f->name, MAX_DEPTH);
    }

    Cell *cells = new_frame(f);
    Node *arg = site->a;
    for (Symbol *p = f->locals; p && arg; p = p->next) {
        if (!p->is_param) {
            continue;
        }
        if (p->type.arr) {
            /* An array travels by reference, so the callee writes the caller's values. */
            Symbol *src = need_sym(caller, arg->name, arg->line);
            Cell *from = &caller->cells[src->slot];
            cells[p->slot].data = from->data;
            cells[p->slot].len = from->len;
            cells[p->slot].owned = 0;
        } else {
            cells[p->slot].num = narrow(eval(arg, caller).num, p->type.kind);
        }
        arg = arg->next;
    }

    Frame fr;
    fr.fn = f;
    fr.cells = cells;

    TypeKind kind = result_kind(f);
    TypeKind hold = kind == TY_VOID ? TY_W : kind;
    Value out = value_of(0, hold);
    if (exec_list(f->body, &fr, &out) != FLOW_RET) {
        out = value_of(0, hold);
    }
    out = cast_to(out, hold);
    if (kind == TY_VOID) {
        out.kind = TY_VOID;
    }

    drop_frame(f, cells);
    depth--;
    return out;
}

static Value eval(Node *e, Frame *fr) {
    switch (e->kind) {
    case N_NUM:
        return value_of(e->num, TY_W);
    case N_VAR: {
        Symbol *s = need_sym(fr, e->name, e->line);
        return value_of(fr->cells[s->slot].num, s->type.kind);
    }
    case N_INDEX: {
        Symbol *s = need_sym(fr, e->name, e->line);
        Value idx = cast_to(eval(e->a, fr), TY_W);
        return value_of(*elem_ptr(fr, s, idx.num, e->line), s->type.kind);
    }
    case N_UNARY: {
        Value v = eval(e->a, fr);
        return arith(OP_SUB, value_of(0, v.kind), v, e->line);
    }
    case N_BIN: {
        if (e->op == OP_AND) {
            if (!truthy(eval(e->a, fr))) {
                return value_of(0, TY_W);
            }
            return value_of(truthy(eval(e->b, fr)), TY_W);
        }
        if (e->op == OP_OR) {
            if (truthy(eval(e->a, fr))) {
                return value_of(1, TY_W);
            }
            return value_of(truthy(eval(e->b, fr)), TY_W);
        }
        Value left = eval(e->a, fr);
        Value right = eval(e->b, fr);
        if (e->op == OP_LT || e->op == OP_GT || e->op == OP_LE || e->op == OP_GE ||
            e->op == OP_EQ || e->op == OP_NE) {
            return compare(e->op, left, right);
        }
        return arith(e->op, left, right, e->line);
    }
    case N_CALL:
        return call(e, fr);
    default:
        die(e->line, "this expression cannot be run");
        return value_of(0, TY_W);
    }
}

static void assign(Node *s, Frame *fr) {
    Symbol *sym = need_sym(fr, s->name, s->line);
    if (!s->a && s->b && s->b->kind == N_ROW) {
        long long i = 0;
        for (Node *v = s->b->a; v; v = v->next, i++) {
            Value item = eval(v, fr);
            *elem_ptr(fr, sym, i, s->line) = narrow(item.num, sym->type.kind);
        }
        return;
    }
    if (s->a) {
        Value idx = cast_to(eval(s->a, fr), TY_W);
        Value rhs = eval(s->b, fr);
        *elem_ptr(fr, sym, idx.num, s->line) = narrow(rhs.num, sym->type.kind);
        return;
    }
    fr->cells[sym->slot].num = narrow(eval(s->b, fr).num, sym->type.kind);
}

static Flow exec_list(Node *s, Frame *fr, Value *out) {
    for (; s; s = s->next) {
        switch (s->kind) {
        case N_DECL:
            /* The frame already holds every name this call declares. */
            break;
        case N_ASSIGN:
            assign(s, fr);
            break;
        case N_IF: {
            Node *branch = truthy(eval(s->a, fr)) ? s->b : s->c;
            if (exec_list(branch, fr, out) == FLOW_RET) {
                return FLOW_RET;
            }
            break;
        }
        case N_WHILE:
            while (truthy(eval(s->a, fr))) {
                if (exec_list(s->b, fr, out) == FLOW_RET) {
                    return FLOW_RET;
                }
            }
            break;
        case N_FOR: {
            Symbol *sym = need_sym(fr, s->name, s->line);
            Cell *c = &fr->cells[sym->slot];
            c->num = narrow(eval(s->a, fr).num, sym->type.kind);
            /* The end is read again on every turn, the way the compiled loop reads it. */
            while (truthy(compare(OP_LT, value_of(c->num, sym->type.kind), eval(s->b, fr)))) {
                if (exec_list(s->c, fr, out) == FLOW_RET) {
                    return FLOW_RET;
                }
                c->num = narrow(c->num + 1, sym->type.kind);
            }
            break;
        }
        case N_INC:
        case N_DEC: {
            Symbol *sym = need_sym(fr, s->name, s->line);
            Cell *c = &fr->cells[sym->slot];
            c->num = narrow(c->num + (s->kind == N_INC ? 1 : -1), sym->type.kind);
            break;
        }
        case N_RETURN:
            *out = s->a ? eval(s->a, fr) : value_of(0, TY_W);
            return FLOW_RET;
        case N_PRINT: {
            Value v = cast_to(eval(s->a, fr), TY_W);
            printf("%d\n", (int)v.num);
            break;
        }
        case N_CALL:
            call(s, fr);
            break;
        default:
            die(s->line, "this statement cannot be run");
        }
    }
    return FLOW_NEXT;
}

int interp_run(void) {
    Func *main_fn = NULL;
    for (Func *f = sem_funcs(); f; f = f->next) {
        int n = 0;
        for (Symbol *s = f->locals; s; s = s->next) {
            s->slot = n++;
        }
        f->nslots = n;
        if (strcmp(f->name, "main") == 0) {
            main_fn = f;
        }
    }
    if (!main_fn) {
        fprintf(stderr, "%s: error: this program has no function named 'main'\n", source_path);
        return 1;
    }
    if (main_fn->nparams != 0) {
        fprintf(stderr, "%s:%d: error: 'main' is the starting point, so it takes no arguments\n",
                source_path, main_fn->line);
        return 1;
    }

    Node site;
    memset(&site, 0, sizeof(site));
    site.kind = N_CALL;
    site.name = main_fn->name;
    site.line = main_fn->line;

    Frame top;
    top.fn = main_fn;
    top.cells = NULL;

    Value result = call(&site, &top);
    fflush(stdout);
    return (int)result.num;
}
