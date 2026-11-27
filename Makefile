# Compressor — Phase 1 interpreter and Phase 2 AOT compiler.
#
#   make            build both compressor-run and compressor
#   make run        build only the Phase 1 interpreter
#   make compiler   build only the Phase 2 AOT compiler
#   make test       build both, then run the test suite
#   make clean      remove build/ and both programs

CC       ?= cc
FLEX     ?= flex
BISON    ?= bison

BUILD    := build
WARN     := -Wall -Wextra -Wno-unused-function
CFLAGS   ?= -std=c11 -O2
CPPFLAGS += -I src -I $(BUILD)

# Flex and Bison write the two generated files, and their own code is not ours
# to keep warning-clean, so it is compiled quietly.
GENFLAGS := -std=c11 -O2 -w

SHARED   := $(BUILD)/parser.tab.o $(BUILD)/lex.yy.o $(BUILD)/ast.o $(BUILD)/sem.o
RUNOBJ   := $(SHARED) $(BUILD)/interp.o $(BUILD)/run.o
CCOBJ    := $(SHARED) $(BUILD)/codegen.o $(BUILD)/main.o

.PHONY: all run compiler test clean
.SUFFIXES:

all: compressor-run compressor

run: compressor-run
compiler: compressor

compressor-run: $(RUNOBJ)
	$(CC) $(CFLAGS) -o $@ $(RUNOBJ)

compressor: $(CCOBJ)
	$(CC) $(CFLAGS) -o $@ $(CCOBJ)

$(BUILD):
	mkdir -p $(BUILD)

# Bison writes the parser and the token header in one run.
$(BUILD)/parser.tab.c $(BUILD)/parser.tab.h: src/parser.y | $(BUILD)
	$(BISON) -d -o $(BUILD)/parser.tab.c src/parser.y

$(BUILD)/lex.yy.c: src/lexer.l $(BUILD)/parser.tab.h | $(BUILD)
	$(FLEX) -o $(BUILD)/lex.yy.c src/lexer.l

$(BUILD)/parser.tab.o: $(BUILD)/parser.tab.c
	$(CC) $(GENFLAGS) $(CPPFLAGS) -c -o $@ $<

$(BUILD)/lex.yy.o: $(BUILD)/lex.yy.c $(BUILD)/parser.tab.h
	$(CC) $(GENFLAGS) $(CPPFLAGS) -c -o $@ $<

$(BUILD)/%.o: src/%.c $(BUILD)/parser.tab.h | $(BUILD)
	$(CC) $(CFLAGS) $(WARN) $(CPPFLAGS) -c -o $@ $<

$(BUILD)/ast.o:     src/ast.h
$(BUILD)/sem.o:     src/ast.h src/sem.h
$(BUILD)/interp.o:  src/ast.h src/sem.h src/interp.h
$(BUILD)/run.o:     src/ast.h src/sem.h src/interp.h
$(BUILD)/codegen.o: src/ast.h src/sem.h src/codegen.h
$(BUILD)/main.o:    src/ast.h src/sem.h src/codegen.h

test: all
	./run_tests.sh

clean:
	rm -rf $(BUILD) compressor-run compressor compressor-run.exe compressor.exe
	rm -f *.pdb *.ll
