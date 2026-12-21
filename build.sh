#!/usr/bin/env bash
# Compile all versions into ./bin
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p bin
# No -ffast-math, no FMA contraction: results stay bit-identical across versions.
FLAGS="-O3 -std=c++17 -ffp-contract=off -Wall -Wextra -DOMPI_SKIP_MPICXX"
g++    $FLAGS src/sequential.cpp      -o bin/sequential
mpicxx $FLAGS src/mpi_blocking.cpp    -o bin/mpi_blocking
mpicxx $FLAGS src/mpi_nonblocking.cpp -o bin/mpi_nonblocking
mpicxx $FLAGS src/mpi_2d.cpp          -o bin/mpi_2d
echo "Built: bin/sequential bin/mpi_blocking bin/mpi_nonblocking bin/mpi_2d"
