# Lab 1 - Heat diffusion as repeated 3x3 convolution (OpenMP)

## Build
    ./build.sh            # needs g++ with OpenMP (sudo apt install g++ libomp-dev)

## Run
    ./bin/conv --input heat_matrix.csv --threads 1,2,4,8 --repeat 5
Options: `--n 4000` `--iters 100` `--repeat 5` `--threads a,b,c` `--csv file` `--save out.bin`.
Without `--input` a built-in synthetic map is used. The program runs the sequential version and
Par1/Par2/Par3, checks every result bit-by-bit against the sequential one, and writes all timings to a CSV.

Input formats: text/CSV (space, comma, semicolon or tab separated, optionally preceded by "4000 4000",
no header or index column) or raw binary float64/float32, row-major.

## Benchmark and report
    ./bench.sh heat_matrix.csv        # writes results_omp.csv and machine_omp.txt
    python3 report/make_report.py --github URL    # needs pdflatex with Vietnamese support

## Pack
    ./pack.sh <StudentID>             # creates Lab_1_<StudentID>.zip
