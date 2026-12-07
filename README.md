# Compressor

Our language for integer algorithms, in two phases. One Flex lexer and one Bison
grammar serve both, so both accept exactly the same language.

| Phase | Program | What it does |
| --- | --- | --- |
| 1 | `compressor-run` | Runs a `.cpr` file directly. No intermediate code. No LLVM needed. |
| 2 | `compressor` | Writes LLVM IR; `clang` turns it into a native binary (AOT). |

**`README.pdf` in this folder is the full submission document.** This file is the
short version.

## Dependencies

```
sudo apt update
sudo apt install -y build-essential flex bison      # phase 1
sudo apt install -y clang llvm                      # phase 2 as well
```

Phase 2 needs clang 15 or newer (the IR uses opaque pointers). On Ubuntu 22.04
`clang` is 14, so `sudo apt install -y clang-15 llvm-15` and write `clang-15`
wherever `clang` appears below.

## Build

```
make
```

`make run` builds the interpreter alone, `make compiler` the compiler alone,
`make clean` removes everything.

## Phase 1 — interpret

```
./compressor-run examples/abs.cpr
```

```
3
0
8
5
```

`--check` stops after parsing and the semantic pass without running the program.
Execution starts at `main`, and what `main` returns becomes the exit status.
The interpreter checks every array subscript and divisor and reports the line:

```
prog.cpr:5: runtime error: index 7 is outside 'a', which holds 3 values
```

## Phase 2 — compile ahead of time

```
./compressor examples/abs.cpr -o abs.ll
clang abs.ll -o abs
./abs
```

`lli abs.ll` runs the same IR without linking it.

## Test both phases

```
make test          # or: ./run_tests.sh
```

Every example goes through Phase 1 and Phase 2. Each run is compared against
`tests/expected/`, and the two phases are compared against each other. Exits 0
when all pass. Without clang it checks Phase 1 only and says so.

## Language

A bare name is a word (signed 32-bit). `b` is a signed byte, `h` a signed
16-bit value. Newlines separate statements, spaces separate names, brackets are
required.

| Written as | Meaning |
| --- | --- |
| `[f(a, b)] { }` | Define `f`; `-> h` before `]` gives it a result width |
| `[f(a:b, c[], d:h[])] { }` | Byte parameter, word array, half array |
| `[f(x)]` | Call `f`, as a statement or a value |
| `x y z` / `x y : b` | Declare words / bytes |
| `a[8]` / `a:h[8]` | Local array of 8 words / halves |
| `x = 5`, `a[i] = 5`, `a = [5 2 4]` | Assign; the last fills from the front |
| `(? c) { } { }` | If, else |
| `(@ c) { }` | While |
| `(# i 0 n) { }` | Count `i` from 0 while `i < n` |
| `# i 0 n { }` / `? c { } { }` | The same loop and if, written without brackets |
| `AHF` | A filler word: skipped wherever it appears, never an error |
| `(+ i)` / `(- i)` | Add one, take one |
| `(> e)` / `(>)` | Return a value, return with no result |
| `(! e)` | Print as decimal, then a newline |
| `+ - * / %`, `< > <= >= == !=`, `& \|` | `&` and `\|` stop early; `//` is a comment |

`b`, `h` and `w` are width names, so they are not usable as variable names.

## Files

```
src/lexer.l    Flex lexer                  src/interp.c  phase 1 evaluator
src/parser.y   Bison grammar, builds the   src/run.c     phase 1 main
               program in memory           src/codegen.c phase 2 LLVM IR writer
src/ast.[ch]   nodes                       src/main.c    phase 2 main
src/sem.[ch]   semantic pass
examples/      nine .cpr programs          tests/expected/  their output
Makefile       Linux build                 run_tests.sh     the test suite
build.ps1, test.ps1   Windows convenience only, not needed on Linux
```

See `examples/` for absolute value, factorial, gcd and lcm, insertion sort, array maximum,
merge sort, a prime sieve, short-circuit `&` and `|`, and the `b`/`h` widths.
