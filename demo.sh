#!/bin/bash
# demo.sh - runs every stage of the C_ITU compiler on one program and shows its output
# Usage: ./demo.sh [file.citu]      (default: examples/demo.citu)

src=${1:-examples/demo.citu}
b=$(basename "$src" .citu)

step() {
    echo
    echo "=================== $1 ==================="
    read -p "(press Enter) " _ < /dev/tty
}

make -s || exit 1

step "Source program: $src"
cat -n "$src"

step "1. Lexer  ->  outputs/$b.tok"
./lexer "$src" || exit 1
head -20 "outputs/$b.tok"

step "2. Parser  ->  outputs/$b.ast"
./parser "outputs/$b.tok" || exit 1
head -30 "outputs/$b.ast"

step "3. Semantic analysis  ->  outputs/$b.sym"
./semantic "outputs/$b.ast" || exit 1
cat "outputs/$b.sym"

step "3. Semantic analysis  ->  outputs/$b.sast (types added)"
head -30 "outputs/$b.sast"

step "4. Code gen 1  ->  outputs/$b.tac"
./tacgen "outputs/$b.sast" || exit 1
cat "outputs/$b.tac"

step "5. Optimizer 1  ->  outputs/$b.opt.tac"
./opt1 "outputs/$b.tac" || exit 1
cat "outputs/$b.opt.tac"

step "6. Code gen 2  ->  outputs/$b.asm (first function)"
./asmgen "outputs/$b.opt.tac" || exit 1
sed -n '/^section .text/,$p' "outputs/$b.asm" | head -45

step "7. Optimizer 2  ->  outputs/$b.opt.asm (changes made)"
./opt2 "outputs/$b.asm" || exit 1
grep "peephole" "outputs/$b.opt.asm" | head -15

step "8. Exe gen + linker  ->  ./$b"
./linker -o "$b" "outputs/$b.sym" || exit 1
cat "outputs/$b.link"

step "Run ./$b"
./"$b"
