#include "sem.h"

#include <stdlib.h>
#include <string.h>

static Func *funcs = NULL;
static Func *cur = NULL;

static int rank_of(TypeKind kind) {
    switch (kind) {
    case TY_B:
        return 8;
    case TY_H:
        return 16;
    case TY_W:
        return 32;
    default:
        return 0;
    }
}

static TypeKind wider(TypeKind a, TypeKind b) {
    return rank_of(a) >= rank_of(b) ? a : b;
}

static int fits_i32(long long v) {
    return v >= -2147483647LL - 1 && v <= 2147483647LL;
}

static Symbol *lookup(const char *name) {
    for (Symbol *s = cur->locals; s; s = s->next) {
        if (strcmp(s->name, name) == 0) {
            return s;
        }
    }
    return NULL;
}

static Func *find_func(const char *name) {
    for (Func *f = funcs; f; f = f->next) {
        if (strcmp(f->name, name) == 0) {
            return f;
        }
    }
    return NULL;
}

static Symbol *add_symbol(const char *name, Type type, int is_param, int line) {
    Symbol *s = calloc(1, sizeof(*s));
    if (!s) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    s->name = xstrdup(name);
    s->type = type;
    s->is_param = is_param;
    s->line = line;
    if (!cur->locals) {
        cur->locals = s;
    } else {
        Symbol *p = cur->locals;
        while (p->next) {
            p = p->next;
        }
        p->next = s;
    }
    return s;
}

static int is_scalar(Type t) {
    return t.kind == TY_B || t.kind == TY_H || t.kind == TY_W;
}

static void require_scalar(Node *e, Type t, const char *what) {
    if (!is_scalar(t) || t.arr != 0) {
        comp_error(e->line, "%s must be a single number", what);
    }
}

static Type sem_expr(Node *e);

static Type sem_call(Node *e, int as_value) {
    Func *f = find_func(e->name);
    if (!f) {
        comp_error(e->line, "no function named '%s'", e->name);
        e->type.kind = TY_W;
        return e->type;
    }
    int nargs = 0;
    for (Node *a = e->a; a; a = a->next) {
        nargs++;
    }
    if (nargs != f->nparams) {
        comp_error(e->line, "'%s' takes %d argument%s, not %d", f->name, f->nparams,
                   f->nparams == 1 ? "" : "s", nargs);
    }
    int i = 0;
    for (Node *a = e->a; a; a = a->next, i++) {
        Type at = sem_expr(a);
        Symbol *p = NULL;
        int seen = 0;
        for (Symbol *s = f->locals; s; s = s->next) {
            if (!s->is_param) {
                continue;
            }
            if (seen == i) {
                p = s;
                break;
            }
            seen++;
        }
        if (!p) {
            continue;
        }
        if (p->type.arr) {
            if (!at.arr) {
                comp_error(a->line, "argument %d of '%s' must be an array", i + 1, f->name);
            } else if (a->kind != N_VAR) {
                comp_error(a->line, "argument %d of '%s' must be the name of an array", i + 1,
                           f->name);
            } else if (at.kind != p->type.kind) {
                comp_error(a->line, "argument %d of '%s' is %s[], expected %s[]", i + 1, f->name,
                           type_name(at.kind), type_name(p->type.kind));
            }
        } else if (at.arr || !is_scalar(at)) {
            comp_error(a->line, "argument %d of '%s' must be a single number", i + 1, f->name);
        }
    }
    if (as_value && f->ret.kind == TY_VOID) {
        comp_error(e->line, "'%s' does not return a value", f->name);
        e->type.kind = TY_W;
        return e->type;
    }
    e->type = f->ret;
    if (e->type.kind == TY_VOID || e->type.kind == TY_NONE) {
        e->type.kind = TY_VOID;
    }
    return e->type;
}

static Type sem_expr(Node *e) {
    if (!e) {
        Type t = {TY_W, 0};
        return t;
    }
    switch (e->kind) {
    case N_NUM:
        if (!fits_i32(e->num)) {
            comp_error(e->line, "integer %lld does not fit in a word", e->num);
        }
        e->type.kind = TY_W;
        e->type.arr = 0;
        return e->type;
    case N_VAR: {
        Symbol *s = lookup(e->name);
        if (!s) {
            comp_error(e->line, "no variable named '%s'", e->name);
            e->type.kind = TY_W;
            return e->type;
        }
        if (s->type.arr) {
            e->type = s->type;
            return e->type;
        }
        e->type = s->type;
        e->type.arr = 0;
        return e->type;
    }
    case N_INDEX: {
        Symbol *s = lookup(e->name);
        if (!s) {
            comp_error(e->line, "no variable named '%s'", e->name);
        } else if (!s->type.arr) {
            comp_error(e->line, "'%s' is not an array", e->name);
        }
        Type it = sem_expr(e->a);
        require_scalar(e->a, it, "an index");
        e->type.kind = s ? s->type.kind : TY_W;
        e->type.arr = 0;
        return e->type;
    }
    case N_CALL:
        return sem_call(e, 1);
    case N_ROW: {
        int count = 0;
        for (Node *v = e->a; v; v = v->next) {
            Type t = sem_expr(v);
            require_scalar(v, t, "an array value");
            count++;
        }
        if (count == 0) {
            comp_error(e->line, "an array row needs at least one value");
        }
        e->type.kind = TY_W;
        e->type.arr = count;
        e->num = count;
        return e->type;
    }
    case N_UNARY: {
        Type t = sem_expr(e->a);
        require_scalar(e->a, t, "a negated value");
        e->type = t;
        e->type.arr = 0;
        return e->type;
    }
    case N_BIN: {
        Type lt = sem_expr(e->a);
        Type rt = sem_expr(e->b);
        require_scalar(e->a, lt, "the left side");
        require_scalar(e->b, rt, "the right side");
        if (e->op == OP_AND || e->op == OP_OR || e->op == OP_LT || e->op == OP_GT || e->op == OP_LE ||
            e->op == OP_GE || e->op == OP_EQ || e->op == OP_NE) {
            e->type.kind = TY_W;
        } else {
            e->type.kind = wider(lt.kind, rt.kind);
        }
        e->type.arr = 0;
        return e->type;
    }
    default:
        comp_error(e->line, "expression is not valid here");
        e->type.kind = TY_W;
        return e->type;
    }
}

static long long fold_size(Node *e, int *ok) {
    if (!e) {
        *ok = 0;
        return 0;
    }
    if (e->kind == N_NUM) {
        *ok = 1;
        return e->num;
    }
    if (e->kind == N_UNARY && e->op == OP_NEG && e->a && e->a->kind == N_NUM) {
        *ok = 1;
        return -e->a->num;
    }
    *ok = 0;
    return 0;
}

static void declare_one(const char *name, Type type, int line) {
    if (!name) {
        return;
    }
    if (lookup(name)) {
        comp_error(line, "'%s' is already declared", name);
        return;
    }
    if (find_func(name)) {
        comp_error(line, "'%s' is already a function", name);
        return;
    }
    add_symbol(name, type, 0, line);
}

static void sem_decl(Node *d) {
    Type type = d->type;
    type.arr = 0;
    if (d->a) {
        int ok = 0;
        long long n = fold_size(d->a, &ok);
        if (!ok || n <= 0 || n > 1048576) {
            comp_error(d->line, "array length must be a constant from 1 to 1048576");
            n = 1;
        }
        type.arr = (int)n;
        if (d->extra) {
            comp_error(d->line, "an array declaration has one name");
        }
    }
    if (type.kind == TY_NONE) {
        type.kind = TY_W;
    }
    declare_one(d->name, type, d->line);
    if (!d->a) {
        for (Node *e = d->extra; e; e = e->next) {
            declare_one(e->name, type, e->line);
        }
    }
}

static void sem_stmts(Node *s);

static void sem_assign(Node *s) {
    Symbol *sym = lookup(s->name);
    if (!sym) {
        comp_error(s->line, "no variable named '%s'", s->name);
        if (s->b) {
            sem_expr(s->b);
        }
        return;
    }
    if (!s->a && s->b && s->b->kind == N_ROW) {
        Type row = sem_expr(s->b);
        if (!sym->type.arr) {
            comp_error(s->line, "'%s' is not an array", s->name);
            return;
        }
        if (sym->type.arr < 0) {
            comp_error(s->line, "a row can be stored only in an array with a known length");
            return;
        }
        if (row.arr > sym->type.arr) {
            comp_error(s->line, "this row has %d values and '%s' holds %d", row.arr, s->name, sym->type.arr);
        }
        return;
    }
    if (s->a) {
        if (!sym->type.arr) {
            comp_error(s->line, "'%s' is not an array", s->name);
        }
        Type it = sem_expr(s->a);
        require_scalar(s->a, it, "an index");
        Type rt = sem_expr(s->b);
        require_scalar(s->b, rt, "the stored value");
        return;
    }
    if (sym->type.arr) {
        comp_error(s->line, "'%s' is an array and needs an index, or a row on the right", s->name);
        if (s->b) {
            sem_expr(s->b);
        }
        return;
    }
    Type rt = sem_expr(s->b);
    require_scalar(s->b, rt, "the stored value");
}

static void sem_stmts(Node *s) {
    for (; s; s = s->next) {
        switch (s->kind) {
        case N_DECL:
            sem_decl(s);
            break;
        case N_ASSIGN:
            sem_assign(s);
            break;
        case N_IF: {
            Type c = sem_expr(s->a);
            require_scalar(s->a, c, "a condition");
            sem_stmts(s->b);
            sem_stmts(s->c);
            break;
        }
        case N_WHILE: {
            Type c = sem_expr(s->a);
            require_scalar(s->a, c, "a condition");
            sem_stmts(s->b);
            break;
        }
        case N_FOR: {
            Type st = sem_expr(s->a);
            Type en = sem_expr(s->b);
            require_scalar(s->a, st, "a count start");
            require_scalar(s->b, en, "a count end");
            Symbol *sym = lookup(s->name);
            if (!sym) {
                Type t = {TY_W, 0};
                sym = add_symbol(s->name, t, 0, s->line);
            } else if (sym->type.arr || !is_scalar(sym->type)) {
                comp_error(s->line, "'%s' cannot be used as a count", s->name);
            }
            sem_stmts(s->c);
            break;
        }
        case N_INC:
        case N_DEC: {
            Symbol *sym = lookup(s->name);
            if (!sym) {
                comp_error(s->line, "no variable named '%s'", s->name);
            } else if (sym->type.arr) {
                comp_error(s->line, "'%s' is an array", s->name);
            }
            break;
        }
        case N_RETURN:
            if (s->a) {
                Type t = sem_expr(s->a);
                require_scalar(s->a, t, "a returned value");
                if (cur->ret.kind == TY_VOID) {
                    comp_error(s->line, "'%s' does not return a value", cur->name);
                }
            } else if (cur->ret.kind != TY_VOID) {
                comp_error(s->line, "'%s' must return a %s", cur->name, type_name(cur->ret.kind));
            }
            break;
        case N_PRINT: {
            Type t = sem_expr(s->a);
            require_scalar(s->a, t, "a printed value");
            break;
        }
        case N_CALL:
            sem_call(s, 0);
            break;
        default:
            comp_error(s->line, "statement is not valid here");
            break;
        }
    }
}

static void note_return_shapes(Node *s, int *val, int *none) {
    for (; s; s = s->next) {
        switch (s->kind) {
        case N_RETURN:
            if (s->a) {
                *val = 1;
            } else {
                *none = 1;
            }
            break;
        case N_IF:
            note_return_shapes(s->b, val, none);
            note_return_shapes(s->c, val, none);
            break;
        case N_WHILE:
            note_return_shapes(s->b, val, none);
            break;
        case N_FOR:
            note_return_shapes(s->c, val, none);
            break;
        default:
            break;
        }
    }
}

static void install_params(Func *f) {
    cur = f;
    f->nparams = 0;
    for (Node *p = f->params; p; p = p->next) {
        if (lookup(p->name)) {
            comp_error(p->line, "parameter '%s' is declared twice", p->name);
        } else if (find_func(p->name)) {
            comp_error(p->line, "parameter '%s' uses a function name", p->name);
        } else {
            Symbol *s = add_symbol(p->name, p->type, 1, p->line);
            s->param_index = f->nparams;
        }
        f->nparams++;
    }
    cur = NULL;
}

static void sem_one(Func *f) {
    cur = f;
    sem_stmts(f->body);
    cur = NULL;
}

int sem_check(Node *program) {
    funcs = NULL;
    Func *tail = NULL;
    for (Node *n = program; n; n = n->next) {
        if (n->kind != N_FUNC) {
            comp_error(n->line, "only functions can appear at the top level");
            continue;
        }
        if (find_func(n->name)) {
            comp_error(n->line, "function '%s' is declared twice", n->name);
            continue;
        }
        Func *f = calloc(1, sizeof(*f));
        if (!f) {
            fprintf(stderr, "out of memory\n");
            exit(1);
        }
        f->name = n->name;
        f->params = n->a;
        f->body = n->b;
        f->line = n->line;
        f->explicit_ret = n->num != 0;
        if (f->explicit_ret) {
            f->ret.kind = n->type.kind;
        } else {
            f->ret.kind = TY_NONE;
        }
        if (!funcs) {
            funcs = f;
        } else {
            tail->next = f;
        }
        tail = f;
    }

    for (Func *f = funcs; f; f = f->next) {
        int val = 0;
        int none = 0;
        note_return_shapes(f->body, &val, &none);
        if (f->explicit_ret) {
            if (val && f->ret.kind == TY_VOID) {
                comp_error(f->line, "'%s' is declared with no result but returns a value", f->name);
            }
            if (none && f->ret.kind != TY_VOID) {
                comp_error(f->line, "'%s' returns %s, so an empty return is not allowed", f->name,
                           type_name(f->ret.kind));
            }
        } else if (val && none) {
            comp_error(f->line, "'%s' mixes a returned value with an empty return", f->name);
            f->ret.kind = TY_W;
        } else if (val) {
            f->ret.kind = TY_W;
        } else {
            f->ret.kind = TY_VOID;
        }
        f->ret.arr = 0;
    }

    for (Func *f = funcs; f; f = f->next) {
        install_params(f);
    }
    for (Func *f = funcs; f; f = f->next) {
        sem_one(f);
    }
    return error_count;
}

Func *sem_funcs(void) {
    return funcs;
}
