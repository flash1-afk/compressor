#include "ast.h"
#include "interp.h"
#include "sem.h"

#include <stdio.h>
#include <string.h>

int yyparse(void);
extern FILE *yyin;
void lexer_reset(void);

static void usage(void) {
    fprintf(stderr, "usage: compressor-run program.cpr\n");
    fprintf(stderr, "       compressor-run --check program.cpr\n");
}

int main(int argc, char **argv) {
    const char *in_path = NULL;
    int check_only = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            usage();
            return 0;
        } else if (strcmp(argv[i], "-c") == 0 || strcmp(argv[i], "--check") == 0) {
            check_only = 1;
        } else if (argv[i][0] == '-' && argv[i][1] != '\0') {
            fprintf(stderr, "unknown option '%s'\n", argv[i]);
            usage();
            return 1;
        } else if (!in_path) {
            in_path = argv[i];
        } else {
            usage();
            return 1;
        }
    }
    if (!in_path) {
        usage();
        return 1;
    }

    FILE *in = fopen(in_path, "r");
    if (!in) {
        fprintf(stderr, "cannot open '%s'\n", in_path);
        return 1;
    }
    source_path = in_path;
    yyin = in;
    lexer_reset();
    int bad = yyparse();
    fclose(in);
    if (bad || error_count) {
        return 1;
    }
    if (sem_check(program_node) != 0) {
        return 1;
    }
    if (check_only) {
        printf("%s is a valid program\n", in_path);
        return 0;
    }

    /* No intermediate code: the tree Bison built is run as it stands. */
    return interp_run();
}
