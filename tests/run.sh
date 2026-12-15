#!/bin/bash
# tests/run.sh - builds every example in tests/list.txt, runs it and compares the output
# Usage: tests/run.sh            compare with tests/expected/
#        tests/run.sh --update   save the current outputs as the expected ones

cd "$(dirname "$0")/.." || exit 1
mkdir -p tests/expected tests/bin
pass=0; fail=0
while read -r name files; do
    [ -z "$name" ] && continue
    srcs=""
    for f in $files; do srcs="$srcs examples/$f.citu"; done
    if ! ./citu build $srcs -o tests/bin/$name > /dev/null 2>&1; then
        echo "FAIL  $name (does not build)"; fail=$((fail+1)); continue
    fi
    input=tests/inputs/$name.txt
    [ -f "$input" ] || input=/dev/null
    out=$(tests/bin/$name < "$input")
    if [ "$1" = "--update" ]; then
        echo "$out" > tests/expected/$name.txt; echo "saved $name"
    elif [ "$out" = "$(cat tests/expected/$name.txt)" ]; then
        echo "PASS  $name"; pass=$((pass+1))
    else
        echo "FAIL  $name (output differs)"; fail=$((fail+1))
    fi
done < tests/list.txt
[ "$1" = "--update" ] && exit 0
echo "$pass passed, $fail failed"
[ $fail -eq 0 ]
