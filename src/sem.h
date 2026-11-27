#ifndef COMPRESSOR_SEM_H
#define COMPRESSOR_SEM_H

#include "ast.h"

typedef struct Symbol {
    char *name;
    Type type;
    int is_param;
    int param_index;
    int slot;
    int line;
    struct Symbol *next;
} Symbol;

typedef struct Func {
    char *name;
    Type ret;
    int explicit_ret;
    int line;
    Node *params;
    Node *body;
    Symbol *locals;
    int nparams;
    int nslots;
    struct Func *next;
} Func;

int sem_check(Node *program);
Func *sem_funcs(void);

#endif
