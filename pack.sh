#!/usr/bin/env bash
# Usage: ./pack.sh <StudentID>
set -euo pipefail
cd "$(dirname "$0")"
ID="${1:?usage: ./pack.sh <StudentID>}"
rm -f "Lab_2_$ID.zip"
zip -q -r "Lab_2_$ID.zip" src build.sh bench.sh pack.sh README.md results.csv machine.txt report/make_report.py report/logo.png report/report.tex report/report.pdf
echo "Created Lab_2_$ID.zip"
