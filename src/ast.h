#ifndef COMPRESSOR_AST_H
#define COMPRESSOR_AST_H

#include <stdio.h>

typedef enum TypeKind {
    TY_NONE = 0,
    TY_B = 1,
    TY_H = 2,
    TY_W = 3,
    TY_VOID = 4
} TypeKind;

typedef struct Type {
    TypeKind kind;
    int arr; /* 0 scalar, >0 local length, -1 open parameter array */
} Type;

typedef enum NodeKind {
    N_FUNC,
    N_PARAM,
    N_DECL,
    N_ASSIGN,
    N_IF,
    N_WHILE,
    N_FOR,
    N_INC,
    N_DEC,
    N_RETURN,
    N_PRINT,
    N_CALL,
    N_VAR,
    N_INDEX,
    N_NUM,
    N_ROW,
    N_BIN,
    N_UNARY
} NodeKind;

enum {
    OP_ADD,
    OP_SUB,
    OP_MUL,
    OP_DIV,
    OP_MOD,
    OP_LT,
    OP_GT,
    OP_LE,
    OP_GE,
    OP_EQ,
    OP_NE,
    OP_AND,
    OP_OR,
    OP_NEG
};

typedef struct Node {
    NodeKind kind;
    int line;
    Type type;
    int op;
    long long num;
    char *name;
    struct Node *a;
    struct Node *b;
    struct Node *c;
    struct Node *next;
    struct Node *extra;
} Node;

extern Node *program_node;
extern int error_count;
extern const char *source_path;

char *xstrdup(const char *s);
Node *new_node(NodeKind kind, int line);
Node *append_node(Node *list, Node *item);
Node *make_num(long long value, int line);
Node *make_var(char *name, int line);
Node *make_index(char *name, Node *index, int line);
Node *make_call(char *name, Node *args, int line);
Node *make_row(Node *values, int line);
Node *make_bin(int op, Node *lhs, Node *rhs, int line);
Node *make_unary(int op, Node *expr, int line);
Node *make_decl(Node *extras, TypeKind kind, Node *size, int line);
Node *make_assign(Node *index, Node *rhs, int line);
Node *make_if(Node *cond, Node *then_s, Node *else_s, int line);
Node *make_while(Node *cond, Node *body, int line);
Node *make_for(char *name, Node *start, Node *end, Node *body, int line);
Node *make_step(NodeKind kind, char *name, int line);
Node *make_return(Node *expr, int line);
Node *make_print(Node *expr, int line);
Node *make_param(char *name, TypeKind kind, int is_array, int line);
Node *make_func(char *name, Node *params, int explicit_ret, TypeKind ret, Node *body, int line);

void comp_error(int line, const char *fmt, ...);
const char *type_name(TypeKind kind);

#endif
