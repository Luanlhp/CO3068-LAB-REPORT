# Lab 2 - Radioactive dispersion (MPI)

## Build
    ./build.sh            # needs g++ and Open MPI (sudo apt install openmpi-bin libopenmpi-dev)

## Run
    ./bin/sequential --input matrix.csv --output seq.bin
    mpirun -np 4 bin/mpi_blocking    --input matrix.csv --output v1.bin
    mpirun -np 4 bin/mpi_nonblocking --input matrix.csv --output v2.bin
    mpirun -np 4 bin/mpi_2d          --input matrix.csv --output v3.bin
    cmp seq.bin v2.bin && echo identical

Options: `--n 4000` `--steps 100` `--dt 1` `--dx 3162.28` `--quiet`.
Without `--input` a built-in synthetic map is used.

Input formats: text/CSV (space, comma, semicolon or tab separated, optionally
preceded by "4000 4000", no header names or index column), or raw binary
float64 / float32, row-major. Output: raw binary float64, row-major.

## Benchmark and report
    PROCS="1 2 4 8" REPEAT=5 ./bench.sh matrix.csv   # writes results.csv and machine.txt
    python3 report/make_report.py --github URL       # needs pdflatex with Vietnamese support

`results.csv`, `machine.txt` and `report/report.pdf` as shipped were measured on
a 2-core cloud machine with the synthetic map. Re-run both commands on the
machine and matrix you are submitting.

## Pack
    ./pack.sh <StudentID>    # creates Lab_2_<StudentID>.zip
