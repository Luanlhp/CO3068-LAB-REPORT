#!/usr/bin/env bash
# Usage: ./bench.sh [matrix_file]        (no file -> built-in synthetic 4000x4000 map)
# Env:   THREADS="1,2,4,8,12"  REPEAT=5  N=4000  ITERS=100
set -euo pipefail
ROOT="$(cd "$(dirname "$0")" && pwd)"
INPUT="${1:-}"
N="${N:-4000}"; ITERS="${ITERS:-100}"; REPEAT="${REPEAT:-5}"
HW="$(nproc)"
if [[ -z "${THREADS:-}" ]]; then
    THREADS=$(printf '%s\n' 1 2 4 8 "$HW" | awk -v m="$HW" '$1<=m' | sort -n | uniq | paste -sd, -)
fi
ARGS=(--n "$N" --iters "$ITERS" --repeat "$REPEAT" --threads "$THREADS" --csv "$ROOT/results_omp.csv")
[[ -n "$INPUT" ]] && ARGS+=(--input "$INPUT")
{
    echo "cpu=$(lscpu 2>/dev/null | sed -n 's/^Model name: *//p' | head -1)"
    echo "cores=$HW"
    echo "compiler=$(g++ --version | head -1)"
    echo "input=$([[ -n "$INPUT" ]] && basename "$INPUT" || echo synthetic)"
    echo "n=$N"
    echo "iters=$ITERS"
    echo "threads=$THREADS"
} > "$ROOT/machine_omp.txt"
"$ROOT/bin/conv" "${ARGS[@]}"
echo "Saved $ROOT/results_omp.csv and $ROOT/machine_omp.txt"
