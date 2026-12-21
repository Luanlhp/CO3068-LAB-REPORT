#!/bin/bash
# Compile all programs of Lab 4.
# NOTE: no -march=native, so the same binary runs on every (possibly
# different) node of the cluster. The binaries must exist at the SAME path
# on all nodes (copy the folder to every node, or use a shared filesystem).
set -e
cd "$(dirname "$0")"

gcc   -O3         -o seq        seq.c
mpicc -O3 -fopenmp -o sync_mpi  sync_mpi.c
mpicc -O3 -fopenmp -o async_mpi async_mpi.c

echo "Build OK: seq, sync_mpi, async_mpi"
