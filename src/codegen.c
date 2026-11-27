#include "codegen.h"

#include "sem.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static FILE *ir;
static Func *cur;
static int tmp_id;
static int lab_id;
static int terminated;
static char cur_block[64];

typedef struct Val {
    int is_const;
    long long iconst;
    char name[48];
    Type type;
} Val;

static void emit(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vfprintf(ir, fmt, ap);
    va_end(ap);
}

static const char *llty(TypeKind kind) {
    switch (kind) {
    case TY_B:
        return "i8";
    case TY_H:
        return "i16";
    case TY_W:
        return "i32";
    default:
        return "i32";
    }
}

static int rank_of(TypeKind kind) {
    switch (kind) {
    case TY_B:
        return 8;
    case TY_H:
        return 16;
    case TY_W:
        return 32;
    default:
        return 32;
    }
}

static TypeKind wider(TypeKind a, TypeKind b) {
    return rank_of(a) >= rank_of(b) ? a : b;
}

static void snap_block(char *dst, size_t n) {
    snprintf(dst, n, "%s", cur_block);
}

static void begin_block(const char *name) {
    if (!terminated) {
        emit("  br label %%%s\n", name);
    }
    emit("%s:\n", name);
    snprintf(cur_block, sizeof(cur_block), "%s", name);
    terminated = 0;
}

static void emit_br(const char *name) {
    emit("  br label %%%s\n", name);
    terminated = 1;
}

static void new_lab(char *dst, size_t n) {
    snprintf(dst, n, "B%d", ++lab_id);
}

static Val fresh(TypeKind kind) {
    Val v;
    memset(&v, 0, sizeof(v));
    snprintf(v.name, sizeof(v.name), "%%t%d", ++tmp_id);
    v.type.kind = kind;
    return v;
}

static Val cval(long long n, TypeKind kind) {
    Val v;
    memset(&v, 0, sizeof(v));
    v.is_const = 1;
    v.iconst = n;
    v.type.kind = kind;
    return v;
}

static void raw_val(char *buf, size_t n, Val v) {
    if (v.is_const) {
        snprintf(buf, n, "%lld", v.iconst);
    } else {
        snprintf(buf, n, "%s", v.name);
    }
}

static long long trunc_const(long long n, TypeKind kind) {
    if (kind == TY_B) {
        return (long long)(signed char)n;
    }
    if (kind == TY_H) {
        return (long long)(short)n;
    }
    return (long long)(int)n;
}

static Val cast_to(Val v, TypeKind dst) {
    if (v.type.kind == dst) {
        return v;
    }
    if (v.is_const) {
        v.iconst = trunc_const(v.iconst, dst);
        v.type.kind = dst;
        return v;
    }
    Val out = fresh(dst);
    if (rank_of(dst) > rank_of(v.type.kind)) {
        emit("  %s = sext %s %s to %s\n", out.name, llty(v.type.kind), v.name, llty(dst));
    } else {
        emit("  %s = trunc %s %s to %s\n", out.name, llty(v.type.kind), v.name, llty(dst));
    }
    return out;
}

static Symbol *find_sym(const char *name) {
    for (Symbol *s = cur->locals; s; s = s->next) {
        if (strcmp(s->name, name) == 0) {
            return s;
        }
    }
    return NULL;
}

static Val load_scalar(Symbol *s) {
    Val v = fresh(s->type.kind);
    emit("  %s = load %s, ptr %%v.%s\n", v.name, llty(s->type.kind), s->name);
    return v;
}

static void store_scalar(Symbol *s, Val v) {
    v = cast_to(v, s->type.kind);
    char raw[64];
    raw_val(raw, sizeof(raw), v);
    emit("  store %s %s, ptr %%v.%s\n", llty(s->type.kind), raw, s->name);
}

static void elem_ptr(char *dest, size_t n, Symbol *s, Val index) {
    index = cast_to(index, TY_W);
    char idx[64];
    if (index.is_const) {
        snprintf(idx, sizeof(idx), "%lld", index.iconst);
    } else {
        snprintf(idx, sizeof(idx), "%%t%d", ++tmp_id);
        emit("  %s = sext i32 %s to i64\n", idx, index.name);
    }
    snprintf(dest, n, "%%t%d", ++tmp_id);
    if (s->type.arr < 0 || s->is_param) {
        char base[64];
        snprintf(base, sizeof(base), "%%t%d", ++tmp_id);
        emit("  %s = load ptr, ptr %%v.%s\n", base, s->name);
        emit("  %s = getelementptr %s, ptr %s, i64 %s\n", dest, llty(s->type.kind), base, idx);
    } else {
        emit("  %s = getelementptr [%d x %s], ptr %%v.%s, i64 0, i64 %s\n", dest, s->type.arr,
             llty(s->type.kind), s->name, idx);
    }
}

static Val load_elem(Symbol *s, Val index) {
    char ptr[64];
    elem_ptr(ptr, sizeof(ptr), s, index);
    Val v = fresh(s->type.kind);
    emit("  %s = load %s, ptr %s\n", v.name, llty(s->type.kind), ptr);
    return v;
}

static void store_elem(Symbol *s, Val index, Val value) {
    value = cast_to(value, s->type.kind);
    char ptr[64];
    elem_ptr(ptr, sizeof(ptr), s, index);
    char raw[64];
    raw_val(raw, sizeof(raw), value);
    emit("  store %s %s, ptr %s\n", llty(s->type.kind), raw, ptr);
}

static Val gen_expr(Node *e);

static void emit_cond(Val v, const char *ift, const char *iff) {
    v = cast_to(v, TY_W);
    char raw[64];
    raw_val(raw, sizeof(raw), v);
    char bit[48];
    snprintf(bit, sizeof(bit), "%%t%d", ++tmp_id);
    emit("  %s = icmp ne i32 %s, 0\n", bit, raw);
    emit("  br i1 %s, label %%%s, label %%%s\n", bit, ift, iff);
    terminated = 1;
}

static Val emit_arith(int op, Val left, Val right) {
    TypeKind kind = wider(left.type.kind, right.type.kind);
    left = cast_to(left, kind);
    right = cast_to(right, kind);
    const char *iop = "add";
    if (op == OP_SUB) {
        iop = "sub";
    } else if (op == OP_MUL) {
        iop = "mul";
    } else if (op == OP_DIV) {
        iop = "sdiv";
    } else if (op == OP_MOD) {
        iop = "srem";
    }
    Val out = fresh(kind);
    char ls[64], rs[64];
    raw_val(ls, sizeof(ls), left);
    raw_val(rs, sizeof(rs), right);
    emit("  %s = %s %s %s, %s\n", out.name, iop, llty(kind), ls, rs);
    return out;
}

static Val emit_cmp(int op, Val left, Val right) {
    TypeKind kind = wider(left.type.kind, right.type.kind);
    left = cast_to(left, kind);
    right = cast_to(right, kind);
    const char *pred = "eq";
    if (op == OP_LT) {
        pred = "slt";
    } else if (op == OP_GT) {
        pred = "sgt";
    } else if (op == OP_LE) {
        pred = "sle";
    } else if (op == OP_GE) {
        pred = "sge";
    } else if (op == OP_NE) {
        pred = "ne";
    }
    char bit[48];
    snprintf(bit, sizeof(bit), "%%t%d", ++tmp_id);
    char ls[64], rs[64];
    raw_val(ls, sizeof(ls), left);
    raw_val(rs, sizeof(rs), right);
    emit("  %s = icmp %s %s %s, %s\n", bit, pred, llty(kind), ls, rs);
    Val out = fresh(TY_W);
    emit("  %s = zext i1 %s to i32\n", out.name, bit);
    return out;
}

static Val truth(Val v) {
    v = cast_to(v, TY_W);
    char raw[64];
    raw_val(raw, sizeof(raw), v);
    char bit[48];
    snprintf(bit, sizeof(bit), "%%t%d", ++tmp_id);
    emit("  %s = icmp ne i32 %s, 0\n", bit, raw);
    Val out = fresh(TY_W);
    emit("  %s = zext i1 %s to i32\n", out.name, bit);
    return out;
}

static Val gen_and(Node *e) {
    char right[32], fals[32], merge[32];
    new_lab(right, sizeof(right));
    new_lab(fals, sizeof(fals));
    new_lab(merge, sizeof(merge));
    emit_cond(gen_expr(e->a), right, fals);
    begin_block(right);
    Val rval = truth(gen_expr(e->b));
    char right_end[64];
    snap_block(right_end, sizeof(right_end));
    emit_br(merge);
    begin_block(fals);
    char false_end[64];
    snap_block(false_end, sizeof(false_end));
    emit_br(merge);
    begin_block(merge);
    Val out = fresh(TY_W);
    emit("  %s = phi i32 [ %s, %%%s ], [ 0, %%%s ]\n", out.name, rval.name, right_end, false_end);
    return out;
}

static Val gen_or(Node *e) {
    char yes[32], right[32], merge[32];
    new_lab(yes, sizeof(yes));
    new_lab(right, sizeof(right));
    new_lab(merge, sizeof(merge));
    emit_cond(gen_expr(e->a), yes, right);
    begin_block(yes);
    char yes_end[64];
    snap_block(yes_end, sizeof(yes_end));
    emit_br(merge);
    begin_block(right);
    Val rval = truth(gen_expr(e->b));
    char right_end[64];
    snap_block(right_end, sizeof(right_end));
    emit_br(merge);
    begin_block(merge);
    Val out = fresh(TY_W);
    emit("  %s = phi i32 [ 1, %%%s ], [ %s, %%%s ]\n", out.name, yes_end, rval.name, right_end);
    return out;
}

static void decay_array(char *dest, size_t n, Symbol *s) {
    snprintf(dest, n, "%%t%d", ++tmp_id);
    if (s->is_param || s->type.arr < 0) {
        emit("  %s = load ptr, ptr %%v.%s\n", dest, s->name);
    } else {
        emit("  %s = getelementptr [%d x %s], ptr %%v.%s, i64 0, i64 0\n", dest, s->type.arr,
             llty(s->type.kind), s->name);
    }
}

static Val gen_call(Node *e) {
    Func *f = NULL;
    for (Func *p = sem_funcs(); p; p = p->next) {
        if (strcmp(p->name, e->name) == 0) {
            f = p;
            break;
        }
    }
    char *ptrs[64];
    char ptrbuf[64][64];
    Val scalars[64];
    int is_ptr[64];
    int n = 0;
    Symbol *param = f ? f->locals : NULL;
    for (Node *a = e->a; a && n < 64; a = a->next, n++) {
        is_ptr[n] = 0;
        while (param && !param->is_param) {
            param = param->next;
        }
        if (param && param->type.arr && a->kind == N_VAR) {
            Symbol *src = find_sym(a->name);
            if (src) {
                decay_array(ptrbuf[n], sizeof(ptrbuf[n]), src);
                ptrs[n] = ptrbuf[n];
                is_ptr[n] = 1;
            }
        } else {
            TypeKind dst = param && !param->type.arr ? param->type.kind : TY_W;
            scalars[n] = cast_to(gen_expr(a), dst);
        }
        if (param) {
            param = param->next;
        }
    }

    int is_main = f && strcmp(f->name, "main") == 0;
    int returns = f && f->ret.kind != TY_VOID && f->ret.kind != TY_NONE;
    TypeKind rk = TY_W;
    if (is_main) {
        returns = 1;
        rk = TY_W;
    } else if (returns) {
        rk = f->ret.kind;
    }
    Val out;
    memset(&out, 0, sizeof(out));
    if (returns) {
        out = fresh(rk);
        emit("  %s = call %s @%s(", out.name, llty(rk), e->name);
    } else {
        out.type.kind = TY_VOID;
        emit("  call void @%s(", e->name);
    }
    for (int i = 0; i < n; i++) {
        if (i) {
            emit(", ");
        }
        if (is_ptr[i]) {
            emit("ptr %s", ptrs[i]);
        } else {
            char raw[64];
            raw_val(raw, sizeof(raw), scalars[i]);
            emit("%s %s", llty(scalars[i].type.kind), raw);
        }
    }
    emit(")\n");
    if (!returns) {
        out.type.kind = TY_VOID;
    }
    return out;
}

static Val gen_expr(Node *e) {
    switch (e->kind) {
    case N_NUM:
        return cval(e->num, TY_W);
    case N_VAR: {
        Symbol *s = find_sym(e->name);
        return load_scalar(s);
    }
    case N_INDEX: {
        Symbol *s = find_sym(e->name);
        return load_elem(s, gen_expr(e->a));
    }
    case N_UNARY: {
        Val v = gen_expr(e->a);
        return emit_arith(OP_SUB, cval(0, v.type.kind), v);
    }
    case N_BIN: {
        if (e->op == OP_AND) {
            return gen_and(e);
        }
        if (e->op == OP_OR) {
            return gen_or(e);
        }
        Val left = gen_expr(e->a);
        Val right = gen_expr(e->b);
        if (e->op == OP_LT || e->op == OP_GT || e->op == OP_LE || e->op == OP_GE || e->op == OP_EQ ||
            e->op == OP_NE) {
            return emit_cmp(e->op, left, right);
        }
        return emit_arith(e->op, left, right);
    }
    case N_CALL:
        return gen_call(e);
    default:
        return cval(0, TY_W);
    }
}

static void gen_stmts(Node *s);

static TypeKind ret_kind(void) {
    if (strcmp(cur->name, "main") == 0) {
        return TY_W;
    }
    if (cur->ret.kind == TY_VOID || cur->ret.kind == TY_NONE) {
        return TY_VOID;
    }
    return cur->ret.kind;
}

static void emit_return(Val v, int has_value) {
    TypeKind kind = ret_kind();
    if (kind == TY_VOID) {
        emit("  ret void\n");
    } else if (!has_value) {
        emit("  ret %s 0\n", llty(kind));
    } else {
        v = cast_to(v, kind);
        char raw[64];
        raw_val(raw, sizeof(raw), v);
        emit("  ret %s %s\n", llty(kind), raw);
    }
    terminated = 1;
}

static void gen_stmts(Node *s) {
    for (; s; s = s->next) {
        if (terminated) {
            char skip[32];
            new_lab(skip, sizeof(skip));
            begin_block(skip);
        }
        switch (s->kind) {
        case N_DECL:
            break;
        case N_ASSIGN: {
            Symbol *sym = find_sym(s->name);
            if (s->b && s->b->kind == N_ROW && !s->a) {
                int i = 0;
                for (Node *v = s->b->a; v; v = v->next, i++) {
                    store_elem(sym, cval(i, TY_W), gen_expr(v));
                }
            } else if (s->a) {
                Val idx = gen_expr(s->a);
                Val rhs = gen_expr(s->b);
                store_elem(sym, idx, rhs);
            } else {
                store_scalar(sym, gen_expr(s->b));
            }
            break;
        }
        case N_IF: {
            char th[32], el[32], mg[32];
            new_lab(th, sizeof(th));
            new_lab(el, sizeof(el));
            new_lab(mg, sizeof(mg));
            if (s->c) {
                emit_cond(gen_expr(s->a), th, el);
            } else {
                emit_cond(gen_expr(s->a), th, mg);
            }
            begin_block(th);
            gen_stmts(s->b);
            if (!terminated) {
                emit_br(mg);
            }
            if (s->c) {
                begin_block(el);
                gen_stmts(s->c);
                if (!terminated) {
                    emit_br(mg);
                }
            }
            begin_block(mg);
            break;
        }
        case N_WHILE: {
            char cond[32], body[32], endb[32];
            new_lab(cond, sizeof(cond));
            new_lab(body, sizeof(body));
            new_lab(endb, sizeof(endb));
            begin_block(cond);
            emit_cond(gen_expr(s->a), body, endb);
            begin_block(body);
            gen_stmts(s->b);
            if (!terminated) {
                emit_br(cond);
            }
            begin_block(endb);
            break;
        }
        case N_FOR: {
            Symbol *sym = find_sym(s->name);
            store_scalar(sym, gen_expr(s->a));
            char cond[32], body[32], endb[32];
            new_lab(cond, sizeof(cond));
            new_lab(body, sizeof(body));
            new_lab(endb, sizeof(endb));
            begin_block(cond);
            Val cmp = emit_cmp(OP_LT, load_scalar(sym), gen_expr(s->b));
            emit_cond(cmp, body, endb);
            begin_block(body);
            gen_stmts(s->c);
            if (!terminated) {
                store_scalar(sym, emit_arith(OP_ADD, load_scalar(sym), cval(1, sym->type.kind)));
                emit_br(cond);
            }
            begin_block(endb);
            break;
        }
        case N_INC:
        case N_DEC: {
            Symbol *sym = find_sym(s->name);
            Val one = cval(1, sym->type.kind);
            Val next = emit_arith(s->kind == N_INC ? OP_ADD : OP_SUB, load_scalar(sym), one);
            store_scalar(sym, next);
            break;
        }
        case N_RETURN:
            if (s->a) {
                emit_return(gen_expr(s->a), 1);
            } else {
                emit_return(cval(0, TY_W), 0);
            }
            break;
        case N_PRINT: {
            Val v = cast_to(gen_expr(s->a), TY_W);
            char raw[64];
            raw_val(raw, sizeof(raw), v);
            emit("  call i32 (ptr, ...) @printf(ptr @.fmt, i32 %s)\n", raw);
            break;
        }
        case N_CALL:
            gen_call(s);
            break;
        default:
            break;
        }
    }
}

static void emit_allocas(Func *f) {
    for (Symbol *s = f->locals; s; s = s->next) {
        if (s->is_param && s->type.arr) {
            emit("  %%v.%s = alloca ptr\n", s->name);
            emit("  store ptr %%a.%s, ptr %%v.%s\n", s->name, s->name);
        } else if (s->is_param) {
            emit("  %%v.%s = alloca %s\n", s->name, llty(s->type.kind));
            emit("  store %s %%a.%s, ptr %%v.%s\n", llty(s->type.kind), s->name, s->name);
        } else if (s->type.arr > 0) {
            emit("  %%v.%s = alloca [%d x %s]\n", s->name, s->type.arr, llty(s->type.kind));
            emit("  store [%d x %s] zeroinitializer, ptr %%v.%s\n", s->type.arr, llty(s->type.kind),
                 s->name);
        } else {
            emit("  %%v.%s = alloca %s\n", s->name, llty(s->type.kind));
            emit("  store %s 0, ptr %%v.%s\n", llty(s->type.kind), s->name);
        }
    }
}

static void emit_func(Func *f) {
    cur = f;
    tmp_id = 0;
    terminated = 0;
    TypeKind kind = ret_kind();
    emit("define %s @%s(", kind == TY_VOID ? "void" : llty(kind), f->name);
    int first = 1;
    for (Symbol *s = f->locals; s; s = s->next) {
        if (!s->is_param) {
            continue;
        }
        if (!first) {
            emit(", ");
        }
        first = 0;
        if (s->type.arr) {
            emit("ptr %%a.%s", s->name);
        } else {
            emit("%s %%a.%s", llty(s->type.kind), s->name);
        }
    }
    emit(") {\n");
    emit("E:\n");
    snprintf(cur_block, sizeof(cur_block), "E");
    terminated = 0;
    emit_allocas(f);
    begin_block("S");
    gen_stmts(f->body);
    if (!terminated) {
        emit_return(cval(0, TY_W), 0);
    }
    emit("}\n\n");
}

int codegen_write(const char *out_path) {
    ir = fopen(out_path, "w");
    if (!ir) {
        comp_error(0, "cannot write '%s'", out_path);
        return 1;
    }
    lab_id = 0;
    emit("; Compressor\n");
    emit("declare i32 @printf(ptr, ...)\n");
    emit("@.fmt = private unnamed_addr constant [4 x i8] c\"%%d\\0A\\00\"\n\n");
    for (Func *f = sem_funcs(); f; f = f->next) {
        emit_func(f);
    }
    fclose(ir);
    ir = NULL;
    return 0;
}
