%{
#include "ast.h"

#include <stdio.h>

int yylex(void);
void yyerror(const char *s);
%}

%define parse.error verbose
%locations

%code requires {
#include "ast.h"
}

%union {
    char *s;
    long long n;
    int width;
    Node *node;
}

%token <s> IDENT
%token <n> NUMBER
%token TB TH TW
%token ARROW LE GE EQ NE
%token TFOR TWHILE TIF TINC TDEC TRET TPRINT
%token TFOR_BARE TIF_BARE
%token NEWLINE

%type <node> program func_list function params param_list param
%type <node> block stmts statement decl_tail more_names opt_asgn
%type <node> expr or_expr and_expr cmp_expr sum term unary primary
%type <node> args arg_list numbers signed index_opt
%type <width> width opt_ret

%start program

%%

program
    : nls func_list                 { program_node = $2; $$ = $2; }
    ;

func_list
    : /* empty */                   { $$ = NULL; }
    | func_list function nls        { $$ = append_node($1, $2); }
    ;

function
    : '[' IDENT '(' params ')' opt_ret ']' nls block
        { $$ = make_func($2, $4, $6 != 0, (TypeKind)$6, $9, @2.first_line); }
    ;

opt_ret
    : /* empty */                   { $$ = 0; }
    | ARROW width                   { $$ = $2; }
    ;

params
    : /* empty */                   { $$ = NULL; }
    | param_list                    { $$ = $1; }
    ;

param_list
    : param                         { $$ = $1; }
    | param_list ',' param          { $$ = append_node($1, $3); }
    ;

param
    : IDENT                         { $$ = make_param($1, TY_W, 0, @1.first_line); }
    | IDENT '[' ']'                 { $$ = make_param($1, TY_W, 1, @1.first_line); }
    | IDENT ':' width               { $$ = make_param($1, (TypeKind)$3, 0, @1.first_line); }
    | IDENT ':' width '[' ']'       { $$ = make_param($1, (TypeKind)$3, 1, @1.first_line); }
    ;

width
    : TB                            { $$ = TY_B; }
    | TH                            { $$ = TY_H; }
    | TW                            { $$ = TY_W; }
    ;

block
    : '{' nls stmts '}'             { $$ = $3; }
    ;

stmts
    : /* empty */                   { $$ = NULL; }
    | stmts statement nls           { $$ = append_node($1, $2); }
    ;

statement
    : IDENT decl_tail               { $2->name = $1; $2->line = @1.first_line; $$ = $2; }
    | TFOR IDENT expr expr ')' block
                                    { $$ = make_for($2, $3, $4, $6, @1.first_line); }
    | TWHILE expr ')' block         { $$ = make_while($2, $4, @1.first_line); }
    | TIF expr ')' block            { $$ = make_if($2, $4, NULL, @1.first_line); }
    | TIF expr ')' block block      { $$ = make_if($2, $4, $5, @1.first_line); }
    /* The same loop and if without brackets:  # i 0 n { }   ? c { } { } */
    | TFOR_BARE IDENT expr expr block
                                    { $$ = make_for($2, $3, $4, $5, @1.first_line); }
    | TIF_BARE expr block           { $$ = make_if($2, $3, NULL, @1.first_line); }
    | TIF_BARE expr block block     { $$ = make_if($2, $3, $4, @1.first_line); }
    | TINC IDENT ')'                { $$ = make_step(N_INC, $2, @1.first_line); }
    | TDEC IDENT ')'                { $$ = make_step(N_DEC, $2, @1.first_line); }
    | TRET ')'                      { $$ = make_return(NULL, @1.first_line); }
    | TRET expr ')'                 { $$ = make_return($2, @1.first_line); }
    | TPRINT expr ')'               { $$ = make_print($2, @1.first_line); }
    | '[' IDENT '(' args ')' ']'    { $$ = make_call($2, $4, @1.first_line); }
    ;

decl_tail
    : more_names                    { $$ = make_decl($1, TY_W, NULL, @1.first_line); }
    | more_names ':' width          { $$ = make_decl($1, (TypeKind)$3, NULL, @1.first_line); }
    | more_names ':' width '[' NUMBER ']'
                                    { $$ = make_decl($1, (TypeKind)$3, make_num($5, @5.first_line), @1.first_line); }
    | '=' expr                      { $$ = make_assign(NULL, $2, @1.first_line); }
    | '[' expr ']' opt_asgn         {
                                        if ($4) {
                                            $$ = make_assign($2, $4, @1.first_line);
                                        } else {
                                            $$ = make_decl(NULL, TY_W, $2, @1.first_line);
                                        }
                                    }
    ;

more_names
    : /* empty */                   { $$ = NULL; }
    | more_names IDENT              { $$ = append_node($1, make_var($2, @2.first_line)); }
    ;

opt_asgn
    : /* empty */                   { $$ = NULL; }
    | '=' expr                      { $$ = $2; }
    ;

expr
    : or_expr                       { $$ = $1; }
    ;

or_expr
    : and_expr                      { $$ = $1; }
    | or_expr '|' and_expr          { $$ = make_bin(OP_OR, $1, $3, @2.first_line); }
    ;

and_expr
    : cmp_expr                      { $$ = $1; }
    | and_expr '&' cmp_expr         { $$ = make_bin(OP_AND, $1, $3, @2.first_line); }
    ;

cmp_expr
    : sum                           { $$ = $1; }
    | cmp_expr '<' sum              { $$ = make_bin(OP_LT, $1, $3, @2.first_line); }
    | cmp_expr '>' sum              { $$ = make_bin(OP_GT, $1, $3, @2.first_line); }
    | cmp_expr LE sum               { $$ = make_bin(OP_LE, $1, $3, @2.first_line); }
    | cmp_expr GE sum               { $$ = make_bin(OP_GE, $1, $3, @2.first_line); }
    | cmp_expr EQ sum               { $$ = make_bin(OP_EQ, $1, $3, @2.first_line); }
    | cmp_expr NE sum               { $$ = make_bin(OP_NE, $1, $3, @2.first_line); }
    ;

sum
    : term                          { $$ = $1; }
    | sum '+' term                  { $$ = make_bin(OP_ADD, $1, $3, @2.first_line); }
    | sum '-' term                  { $$ = make_bin(OP_SUB, $1, $3, @2.first_line); }
    ;

term
    : unary                         { $$ = $1; }
    | term '*' unary                { $$ = make_bin(OP_MUL, $1, $3, @2.first_line); }
    | term '/' unary                { $$ = make_bin(OP_DIV, $1, $3, @2.first_line); }
    | term '%' unary                { $$ = make_bin(OP_MOD, $1, $3, @2.first_line); }
    ;

unary
    : primary                       { $$ = $1; }
    | '-' unary                     { $$ = make_unary(OP_NEG, $2, @1.first_line); }
    ;

primary
    : NUMBER                        { $$ = make_num($1, @1.first_line); }
    | IDENT index_opt               {
                                        if ($2) {
                                            $$ = make_index($1, $2, @1.first_line);
                                        } else {
                                            $$ = make_var($1, @1.first_line);
                                        }
                                    }
    | '(' expr ')'                  { $$ = $2; }
    | '[' IDENT '(' args ')' ']'    { $$ = make_call($2, $4, @2.first_line); }
    | '[' numbers ']'               { $$ = make_row($2, @1.first_line); }
    ;

index_opt
    : /* empty */                   { $$ = NULL; }
    | '[' expr ']'                  { $$ = $2; }
    ;

args
    : /* empty */                   { $$ = NULL; }
    | arg_list                      { $$ = $1; }
    ;

arg_list
    : expr                          { $$ = $1; }
    | arg_list ',' expr             { $$ = append_node($1, $3); }
    ;

numbers
    : signed                        { $$ = $1; }
    | numbers signed                { $$ = append_node($1, $2); }
    ;

signed
    : NUMBER                        { $$ = make_num($1, @1.first_line); }
    | '-' NUMBER                    { $$ = make_num(-$2, @1.first_line); }
    ;

nls
    : /* empty */
    | nls NEWLINE
    ;

%%

void yyerror(const char *s) {
    int line = yylloc.first_line > 0 ? yylloc.first_line : 1;
    comp_error(line, "%s", s);
}
