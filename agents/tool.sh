#!/bin/bash
# The only commands an agent can run, copied into its folder as ./check and ./bench.
# Each reads sol.c or sol.hex there. REPO and ZERO are filled in by run_agent.py.
set -u
REPO='@REPO@'; ZERO='@ZERO@'; W="$(cd "$(dirname "$0")" && pwd)"; MODE="$(basename "$0")"
OUT="$(mktemp -d)"; trap 'rm -rf "$OUT"' EXIT
IMG=gcc:16.2.0
FLAGS="-std=gnu11 -O2 -march=native -Wall -Wextra"
SRC="agents/harness.c src/algos.c src/graph.c src/native.c"
box() { docker run --rm --network none --user "$(id -u):$(id -g)" --cpuset-cpus 2 --memory 4g --memory-swap 4g \
    -v "$REPO:/r:ro" -v "$W:/w:ro" -v "$OUT:/o" -w /r "$IMG" timeout 300 sh -c "$1"; local rc=$?
    [ $rc = 124 ] && echo "FAIL: timed out after 300 s"; return $rc; }
if [ -f "$W/sol.c" ]; then
    if [ "$MODE" = check ]; then
        box "gcc $FLAGS -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -DLINKED $SRC /w/sol.c -o /o/san && /o/san check && echo 'sanitizers: clean'" || exit 1
    fi
    box "gcc $FLAGS -static -DLINKED $SRC /w/sol.c -o /o/h && /o/h $MODE"
else
    "$ZERO" lint --file "$W/sol.hex" > "$OUT/lint" || { head -c 6000 "$OUT/lint"; exit 1; }
    "$ZERO" pack --file "$W/sol.hex" --out "$OUT/sol.bin" > "$OUT/pack" || { cat "$OUT/pack"; exit 1; }
    echo "lint: clean, $(stat -c %s "$OUT/sol.bin") bytes"
    box "gcc $FLAGS -static $SRC -o /o/h && /o/h $MODE /o/sol.bin"
fi
