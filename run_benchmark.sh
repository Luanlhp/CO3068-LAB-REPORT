#!/bin/bash
# Run the runtime comparison: sequential vs synchronous vs asynchronous.
# Usage:   ./run_benchmark.sh [N] [ITERS]
# Env vars (optional):
#   HOSTFILE (default hosts.txt)   PROCS (default "1 2 3")   THREADS (default "1 2 4")
#   REPEAT   (default 5)           MAP_BY (default ppr:1:node)
#   EXTRA    (extra mpirun flags, e.g. --oversubscribe)
# Output: results.csv  (columns: run,mode,N,iters,procs,threads,time[s],heat,rad,shock)
cd "$(dirname "$0")"
N=${1:-2048}
ITERS=${2:-100}
HOSTFILE=${HOSTFILE:-hosts.txt}
PROCS=${PROCS:-"1 2 3"}
THREADS=${THREADS:-"1 2 4"}
REPEAT=${REPEAT:-5}
MAP_BY=${MAP_BY:-ppr:1:node}
OUT=results.csv

echo "run,mode,N,iters,procs,threads,time,heat,rad,shock" > $OUT
to_csv() { grep RESULT | sed -E 's/^RESULT //; s/[A-Za-z]+=//g; s/ /,/g'; }

for R in $(seq 1 $REPEAT); do
  echo "===== run $R/$REPEAT ====="
  echo ">> seq"
  ./seq $N $ITERS | tee /dev/stderr | to_csv | sed "s/^/$R,/" >> $OUT

  for P in $PROCS; do
    for T in $THREADS; do
      for M in sync_mpi async_mpi; do
        echo ">> $M  procs=$P threads=$T"
        OMP_NUM_THREADS=$T mpirun -np $P --hostfile $HOSTFILE --map-by $MAP_BY \
          --bind-to none -x OMP_NUM_THREADS $EXTRA ./$M $N $ITERS \
          | tee /dev/stderr | to_csv | sed "s/^/$R,/" >> $OUT
      done
    done
  done
done
echo "Done -> $OUT"
