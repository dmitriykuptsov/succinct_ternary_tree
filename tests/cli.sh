#!/bin/sh
set -eu
sim=$1
dir=$(mktemp -d)
trap 'rm -f "$dir/keys" "$dir/queries" "$dir/out" "$dir/nul" && rmdir "$dir"' EXIT
printf 'tree\r\nshock\ntee\nstock\nway\n\ntee\nte' > "$dir/keys"
printf 'te\ntee\nteen\ntee\n\nway\nTree\n' > "$dir/queries"
"$sim" --dict "$dir/keys" --queries "$dir/queries" --rounds 3 --word-bits 32 --csv > "$dir/out"
awk -F, '
NR == 1 { if ($10 != "variant" || $11 != "elapsed_ns") exit 1; next }
{
  if (NF != 21 || $1 != 6 || $3 != 7 || $4 != 4 || $6 != 32) exit 1
  bytes = 0
  for (i = 13; i <= 21; i++) bytes += $i
  if (bytes != $12 || $11 < 0) exit 1
  seen[$10]++
}
END {
  if (NR != 13 || seen["binary"] != 3 || seen["ternary"] != 3 ||
      seen["succinct"] != 3 || seen["dense"] != 3) exit 1
}' "$dir/out"
test "$("$sim" --dict "$dir/keys" --lookup tee | grep -c ' found$')" = 4
test "$("$sim" --dict "$dir/keys" --lookup t | grep -c ' absent$')" = 4
"$sim" --size 400 --rounds 2 --seed 0 | grep -q 'queries=400 hits=400'
printf 'foo\000bar\n' > "$dir/nul"
reject() {
  if "$sim" "$@" >/dev/null 2>&1; then
    echo "unexpected success: $*" >&2
    exit 1
  fi
}
reject --dict "$dir/keys" --size 7
reject --dict "$dir/nul"
reject --dict /dev/null
reject --rounds 0
reject --size -4
reject --word-bits 128
echo 'CLI tests passed'
