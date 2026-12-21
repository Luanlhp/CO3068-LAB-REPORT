#!/bin/bash
# Chay benchmark tren MOT may (khong can cum). Tu dong doc so core.
# Usage: ./run_local.sh [N] [ITERS]      (mac dinh N=2048, ITERS=100)
cd "$(dirname "$0")"
CORES=$(nproc)
echo "localhost slots=$CORES" > hosts_local.txt

PROCS=""; for p in 1 2 4 8 16; do [ $p -le $CORES ] && PROCS="$PROCS $p"; done
THREADS="1"; [ $CORES -ge 2 ] && THREADS="1 2"; [ $CORES -ge 4 ] && THREADS="1 2 4"

echo "So core: $CORES | PROCS:$PROCS | THREADS: $THREADS"
HOSTFILE=hosts_local.txt MAP_BY=slot PROCS="$PROCS" THREADS="$THREADS" REPEAT=${REPEAT:-5} \
  ./run_benchmark.sh ${1:-2048} ${2:-100}
