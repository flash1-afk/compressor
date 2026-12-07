#!/bin/sh
# Checks every example twice: once through the Phase 1 interpreter, and once
# through the Phase 2 compiler when an LLVM toolchain is on the machine. Both
# runs are compared against tests/expected, and against each other.

set -u
cd "$(dirname "$0")" || exit 1

BUILD=build
mkdir -p "$BUILD"

if [ ! -x ./compressor-run ] || [ ! -x ./compressor ]; then
    echo "building first"
    make all || exit 1
fi

CLANG=""
for c in clang clang-18 clang-17 clang-16 clang-15; do
    if command -v "$c" >/dev/null 2>&1; then CLANG="$c"; break; fi
done
LLI=""
for c in lli lli-18 lli-17 lli-16 lli-15; do
    if command -v "$c" >/dev/null 2>&1; then LLI="$c"; break; fi
done

if [ -z "$CLANG" ]; then
    echo "note: no clang found, so only Phase 1 is checked"
fi

# A program built on Windows ends its lines with CR LF, so every captured run
# goes through the same filter before it is compared. On Linux this changes
# nothing.
strip_cr() {
    tr -d '\015' < "$1" > "$2"
}

CASES="abs fact gcd insertion max merge primes short widths"
pass=0
fail=0

for name in $CASES; do
    src="examples/$name.cpr"
    want="tests/expected/$name.txt"

    # Phase 1: interpret the program.
    got="$BUILD/$name.interp.out"
    if ! ./compressor-run "$src" > "$got.raw" 2>"$BUILD/$name.interp.err"; then
        echo "FAIL $name (interpreter exited non-zero)"
        cat "$BUILD/$name.interp.err"
        fail=$((fail + 1))
        continue
    fi
    strip_cr "$got.raw" "$got"
    if ! diff -u "$want" "$got" > "$BUILD/$name.interp.diff" 2>&1; then
        echo "FAIL $name (interpreter output)"
        cat "$BUILD/$name.interp.diff"
        fail=$((fail + 1))
        continue
    fi
    echo "ok   $name  phase 1 interpreter"
    pass=$((pass + 1))

    # Phase 2: write LLVM IR, link it, run it.
    if ! ./compressor "$src" -o "$BUILD/$name.ll" > /dev/null; then
        echo "FAIL $name (could not write LLVM IR)"
        fail=$((fail + 1))
        continue
    fi
    [ -n "$CLANG" ] || continue

    if ! "$CLANG" "$BUILD/$name.ll" -o "$BUILD/$name.bin" 2>"$BUILD/$name.link.err"; then
        echo "FAIL $name (clang could not link the IR)"
        cat "$BUILD/$name.link.err"
        fail=$((fail + 1))
        continue
    fi
    aot="$BUILD/$name.aot.out"
    if ! "./$BUILD/$name.bin" > "$aot.raw"; then
        echo "FAIL $name (compiled program exited non-zero)"
        fail=$((fail + 1))
        continue
    fi
    strip_cr "$aot.raw" "$aot"
    if ! diff -u "$want" "$aot" > "$BUILD/$name.aot.diff" 2>&1; then
        echo "FAIL $name (compiled output)"
        cat "$BUILD/$name.aot.diff"
        fail=$((fail + 1))
        continue
    fi
    if ! diff -q "$got" "$aot" > /dev/null; then
        echo "FAIL $name (interpreter and compiler disagree)"
        diff -u "$got" "$aot"
        fail=$((fail + 1))
        continue
    fi
    echo "ok   $name  phase 2 compiler, and it agrees with phase 1"
    pass=$((pass + 1))

    # The same IR under the LLVM interpreter, when it is installed.
    if [ -n "$LLI" ]; then
        jit="$BUILD/$name.jit.out"
        if "$LLI" "$BUILD/$name.ll" > "$jit.raw" 2>/dev/null &&
           strip_cr "$jit.raw" "$jit" &&
           diff -q "$want" "$jit" > /dev/null; then
            echo "ok   $name  phase 2 IR under lli"
            pass=$((pass + 1))
        else
            echo "FAIL $name (lli)"
            fail=$((fail + 1))
        fi
    fi
done

echo
echo "$pass passed, $fail failed"
[ "$fail" -eq 0 ] || exit 1
