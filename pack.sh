#!/usr/bin/env bash
# Usage: ./pack.sh <StudentID>
set -euo pipefail
cd "$(dirname "$0")"
ID="${1:?usage: ./pack.sh <StudentID>}"
rm -f "Lab_1_$ID.zip"
FILES=(src build.sh bench.sh pack.sh README.md report/make_report.py report/logo.png)
for f in results_omp.csv machine_omp.txt report/report.tex report/report.pdf; do [[ -e "$f" ]] && FILES+=("$f"); done
zip -q -r "Lab_1_$ID.zip" "${FILES[@]}"
echo "Created Lab_1_$ID.zip"
