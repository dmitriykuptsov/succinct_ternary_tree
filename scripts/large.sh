#!/bin/sh
# Full-file and million-key benchmarks. Run from the repository root.
set -eu
out=${1:-build/large}
dict=${2:-/usr/share/dict/web2}
mkdir -p "$out"
run() {
    name=$1
    shift
    if [ -e "$out/$name.csv" ]; then
        echo "Choose a fresh output directory. $out/$name.csv exists." >&2
        exit 1
    fi
    echo "Running $name" >&2
    ./simulator --seed 42 --word-bits 64 --csv "$@" > "$out/$name.csv"
}
if [ "$dict" != "-" ]; then
    run words-full-64 --dict "$dict" --rounds 100
    queries=$(mktemp)
    trap 'rm -f "$queries"' EXIT
    # Pair every key with an extension absent from the dictionary.
    LC_ALL=C awk '{
        sub(/\r$/, "")
        if (length($0) && !seen["k" $0]++) keys[++n]=$0
    } END {
        for (i=1; i<=n; ++i) {
            q=keys[i] "!"
            while (("k" q) in seen) q=q "!"
            print keys[i]
            print q
        }
    }' "$dict" > "$queries"
    run words-mixed-64 --dict "$dict" --queries "$queries" --rounds 20
fi
run generated-1000000-64 --size 1000000 --rounds 20
