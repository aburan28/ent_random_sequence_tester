#!/bin/sh
#
#   Reproduce the defects reported in ent-1.4-review.md.
#
#   Usage:  sh review/repro.sh [path-to-ent-binary]
#   Default binary is src/ent; build it first with (cd src && make).
#
#   Every section prints the finding number from the review document.

ENT=${1:-./src/ent}
if [ ! -x "$ENT" ]; then
    echo "ent binary not found at $ENT -- build it with (cd src && make)" >&2
    exit 2
fi

WORK=$(mktemp -d) || exit 2
trap 'rm -rf "$WORK"' EXIT

printf ''      > "$WORK/empty.bin"
printf 'abc'   > "$WORK/three.bin"
: > "$WORK/const.bin"
i=0; while [ $i -lt 1000 ]; do printf 'A' >> "$WORK/const.bin"; i=$((i+1)); done

echo "=============================================================="
echo " 1. Empty input: NaN results, 100 percent compression, exit 0"
echo "=============================================================="
"$ENT" "$WORK/empty.bin"; echo "exit status: $?"

echo
echo "=============================================================="
echo " 2. Input shorter than 6 bytes: Monte Carlo pi is NaN"
echo "=============================================================="
"$ENT" "$WORK/three.bin" | grep 'Monte Carlo'

echo
echo "=============================================================="
echo " 3. Terse mode leaks the -100000 serial-correlation sentinel"
echo "=============================================================="
echo "human-readable output says:"
"$ENT" "$WORK/const.bin" | grep 'Serial correlation'
echo "the same file in -t (CSV) mode says:"
"$ENT" -t "$WORK/const.bin" | tail -1

echo
echo "=============================================================="
echo " 4. Typo 'more than than' on the high-probability branch"
echo "=============================================================="
python3 -c "import sys; sys.stdout.buffer.write(bytes(range(256))*40)" > "$WORK/uniform.bin" 2>/dev/null \
    || perl -e 'print map { chr($_ % 256) } 0..10239' > "$WORK/uniform.bin"
"$ENT" "$WORK/uniform.bin" | grep 'would exceed'

echo
echo "=============================================================="
echo " 5. Unknown option exits 0; diagnostics go to stdout"
echo "=============================================================="
"$ENT" -z "$WORK/const.bin" > /dev/null 2>&1
echo "exit status after 'ent -z': $?   (expected non-zero)"
"$ENT" /nonexistent/file 2>/dev/null | sed -n '1p' \
    | sed 's/^/"Cannot open file" appeared on STDOUT: /'
