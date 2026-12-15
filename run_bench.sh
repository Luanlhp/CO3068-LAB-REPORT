#!/bin/bash
# Benchmark all versions. Usage: ./run_bench.sh [repeats]   (default 3)
# Output: results.csv  (mode,threads,block,run,time_ms)
REP=${1:-3}
MAXT=$(nproc)
THREADS="1 2 4 8 16"
[ ! -x ./lab3 ] && ./compile.sh
echo "mode,threads,block,run,time_ms,checksum" > results.csv
run() {  # mode threads block
  for r in $(seq 1 $REP); do
    out=$(./lab3 $1 $2 $3)
    t=$(echo "$out" | sed -n 's/.*time_ms=\([0-9.]*\).*/\1/p')
    c=$(echo "$out" | sed -n 's/.*checksum=\([^ ]*\).*/\1/p')
    echo "$1,$2,$3,$r,$t,$c" | tee -a results.csv
  done
}
run seq 1 0
run seqopt 1 0
for T in $THREADS; do
  run step $T 16
  run tile $T 64
  run tileopt $T 64
done
# effect of task granularity (max threads)
for B in 1 4 16 64 256; do run step $MAXT $B; done
for B in 16 32 64 128 512; do run tile $MAXT $B; run tileopt $MAXT $B; done
echo "Done -> results.csv (machine has $MAXT logical cores)"
