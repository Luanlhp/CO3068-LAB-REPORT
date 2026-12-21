#!/usr/bin/env bash
# Compile the program into ./bin/conv
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p bin
# No -ffast-math and no FMA contraction: all versions give bit-identical results.
g++ -O3 -march=native -std=c++17 -fopenmp -ffp-contract=off -Wall -Wextra src/conv.cpp -o bin/conv
echo "Built: bin/conv"
