#include "ast.h"
#include "codegen.h"
#include "sem.h"

#include <stdio.h>
#include <string.h>

int yyparse(void);
extern FILE *yyin;
void lexer_reset(void);

static void usage(void) {
    fprintf(stderr, "usage: compressor input.cpr -o output.ll\n");
}

static void default_out(const char *in, char *out, size_t n) {
    snprintf(out, n, "%s", in);
    size_t len = strlen(out);
    if (len >= 4 && strcmp(out + len - 4, ".cpr") == 0) {
        memcpy(out + len - 4, ".ll", 4);
    } else if (len + 3 < n) {
        memcpy(out + len, ".ll", 4);
    }
}

int main(int argc, char **argv) {
    const char *in_path = NULL;
    const char *out_path = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-o") == 0) {
            if (i + 1 >= argc) {
                usage();
                return 1;
            }
            out_path = argv[++i];
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            usage();
            return 0;
        } else if (argv[i][0] == '-') {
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

    char buf[1024];
    if (!out_path) {
        default_out(in_path, buf, sizeof(buf));
        out_path = buf;
    }
    if (codegen_write(out_path) != 0) {
        return 1;
    }
    printf("wrote %s\n", out_path);
    return 0;
}
