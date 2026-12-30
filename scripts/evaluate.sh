#!/bin/sh
# Run from the project root after make. Write fresh CSVs only.
set -eu
out=${1:-build/results}
dict=${2:-/usr/share/dict/web2}
rounds=${ROUNDS:-100}
mkdir -p "$out"
run() {
    name=$1
    shift
    echo "Running $name ($rounds rounds)" >&2
    if [ -e "$out/$name.csv" ]; then
        echo "Output already exists. Choose a fresh output directory." >&2
        exit 1
    fi
    ./simulator --seed 42 --rounds "$rounds" --csv "$@" > "$out/$name.csv"
}
if [ "$dict" != "-" ]; then
    for size in 16384 131072; do
        for width in 64 32; do
            run "words-${size}-${width}" --dict "$dict" --size "$size" --word-bits "$width"
        done
    done
fi
for size in 16384 131072; do
    run "generated-${size}-64" --size "$size" --word-bits 64
done

# A fully reproducible low-entropy control with every 14-bit string.
tmp=$(mktemp -d)
trap 'rm -f "$tmp/keys" "$tmp/queries" && rmdir "$tmp"' EXIT
awk 'BEGIN {
    for (i = 0; i < 16384; ++i) {
        s = ""
        for (j = 8192; j >= 1; j /= 2) s = s (int(i / j) % 2)
        print s
    }
}' > "$tmp/keys"
awk '{ print; if (NR % 2) print substr($0, 1, 13); else print $0 "0" }' \
    "$tmp/keys" > "$tmp/queries"
run binary-alphabet-hits --dict "$tmp/keys" --word-bits 64
run binary-alphabet-mixed --dict "$tmp/keys" --queries "$tmp/queries" --word-bits 64
