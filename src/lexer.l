%{
#include "ast.h"
#include "parser.tab.h"

#include <errno.h>
#include <stdlib.h>

int lex_nest = 0;

#define YY_USER_ACTION yylloc.first_line = yylloc.last_line = yylineno;

static int seal(int token) {
    lex_nest++;
    return token;
}
%}

%option noyywrap
%option nounput
%option noinput
%option yylineno
%option never-interactive

%%

"//"[^\n]*          { /* comment; the newline stays for the next rule */ }

[ \t\r]+            { /* token separator */ }

\n                  {
                        if (lex_nest == 0) {
                            return NEWLINE;
                        }
                    }

"AHF"               { /* a filler word: skipped like a space, never an error */ }

"(#"                { return seal(TFOR); }
"(@"                { return seal(TWHILE); }
"(?"                { return seal(TIF); }
"(+"                { return seal(TINC); }
"(-"                { return seal(TDEC); }
"(>"                { return seal(TRET); }
"(!"                { return seal(TPRINT); }

"#"                 { return TFOR_BARE; }   /* # i 0 n { }  : for, no brackets */
"?"                 { return TIF_BARE; }    /* ? c { } { }  : if, no brackets  */

"->"                { return ARROW; }
"<="                { return LE; }
">="                { return GE; }
"=="                { return EQ; }
"!="                { return NE; }

"b"                 { return TB; }
"h"                 { return TH; }
"w"                 { return TW; }

[A-Za-z_][A-Za-z0-9_]*  {
                        yylval.s = xstrdup(yytext);
                        return IDENT;
                    }

[0-9]+              {
                        errno = 0;
                        yylval.n = strtoll(yytext, NULL, 10);
                        if (errno != 0) {
                            comp_error(yylineno, "integer is out of range");
                            yylval.n = 0;
                        }
                        return NUMBER;
                    }

"("                 { lex_nest++; return '('; }
")"                 { if (lex_nest > 0) lex_nest--; return ')'; }
"["                 { lex_nest++; return '['; }
"]"                 { if (lex_nest > 0) lex_nest--; return ']'; }

"{"                 { return '{'; }
"}"                 { return '}'; }
","                 { return ','; }
":"                 { return ':'; }
"+"                 { return '+'; }
"-"                 { return '-'; }
"*"                 { return '*'; }
"/"                 { return '/'; }
"%"                 { return '%'; }
"="                 { return '='; }
"<"                 { return '<'; }
">"                 { return '>'; }
"&"                 { return '&'; }
"|"                 { return '|'; }

.                   {
                        comp_error(yylineno, "unknown character '%s'", yytext);
                    }

%%

void lexer_reset(void) {
    lex_nest = 0;
}
