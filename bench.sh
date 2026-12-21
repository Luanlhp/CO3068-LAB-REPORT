#!/usr/bin/env bash
# Time every version and check that each output is bit-identical to the sequential one.
# Usage: ./bench.sh [matrix_file]      (no file -> built-in synthetic 4000x4000 map)
# Env:   PROCS="2 4 8"  REPEAT=3  N=4000  STEPS=100  MPIRUN_FLAGS="--hostfile hosts"
set -euo pipefail
ROOT="$(cd "$(dirname "$0")" && pwd)"
INPUT="${1:-}"
PROCS="${PROCS:-2 4}"
REPEAT="${REPEAT:-3}"
N="${N:-4000}"
STEPS="${STEPS:-100}"
MPIRUN_FLAGS="${MPIRUN_FLAGS:---oversubscribe}"
ARGS=(--n "$N" --steps "$STEPS" --quiet)
[[ -n "$INPUT" ]] && ARGS+=(--input "$INPUT")
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
CSV="$ROOT/results.csv"
echo "version,procs,run,total_s,compute_s,identical" > "$CSV"
{
    echo "cpu=$( (lscpu 2>/dev/null | sed -n 's/^Model name: *//p' | head -1) || sysctl -n machdep.cpu.brand_string)"
    echo "cores=$(nproc 2>/dev/null || sysctl -n hw.ncpu)"
    echo "mpi=$(mpirun --version | head -1)"
    echo "input=$([[ -n "$INPUT" ]] && basename "$INPUT" || echo synthetic)"
    echo "n=$N"
    echo "steps=$STEPS"
} > "$ROOT/machine.txt"

record() {  # line run identical
    local v p t c
    v=$(sed -E 's/.*version=([^ ]+).*/\1/' <<<"$1")
    p=$(sed -E 's/.*procs=([^ ]+).*/\1/' <<<"$1")
    t=$(sed -E 's/.*total=([^ ]+).*/\1/' <<<"$1")
    c=$(sed -E 's/.*compute=([^ ]+).*/\1/' <<<"$1")
    echo "$v,$p,$2,$t,$c,$3" >> "$CSV"
    printf '%-12s p=%-3s run %s  total %ss  identical=%s\n' "$v" "$p" "$2" "$t" "$3"
}

for run in $(seq "$REPEAT"); do
    line=$("$ROOT/bin/sequential" "${ARGS[@]}" --output "$TMP/ref.bin" | grep ^RESULT)
    record "$line" "$run" yes
    for p in $PROCS; do
        for v in blocking nonblocking 2d; do
            # shellcheck disable=SC2086
            line=$(mpirun $MPIRUN_FLAGS -np "$p" "$ROOT/bin/mpi_$v" "${ARGS[@]}" --output "$TMP/out.bin" | grep ^RESULT)
            if cmp -s "$TMP/ref.bin" "$TMP/out.bin"; then same=yes; else same=NO; fi
            record "$line" "$run" "$same"
        done
    done
done
echo "Saved $CSV"
