/*
 * common.h - Shared definitions for Lab 4 (Distributed MPI + OpenMP)
 *
 * Model: 2D grid N x N, 3 physical fields stored interleaved per cell:
 *        [ heat | radiation | shock-wave overpressure ]
 * One time step (1 second) = one 3x3 convolution per field.
 * Boundary condition: zero outside the domain.
 *
 * NOTE: the kernels below are the ones used by this submission. If your
 * previous labs (Lab 1-3) define different kernels / grid size / source,
 * just edit K[][][], DEFAULT_N and init_source() here - all three programs
 * (seq, sync_mpi, async_mpi) pick the change up automatically.
 */
#ifndef COMMON_H
#define COMMON_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define NF 3
#define F_HEAT 0
#define F_RAD 1
#define F_SHOCK 2

#define DEFAULT_N 2048
#define DEFAULT_ITERS 100

/* out[r][c] = sum_{i,j} K[f][i][j] * in[r+i-1][c+j-1] */
static const double K[NF][3][3] = {
    /* Heat diffusion: Gaussian blur, conserves energy (sum = 1) */
    {{1.0 / 16, 2.0 / 16, 1.0 / 16},
     {2.0 / 16, 4.0 / 16, 2.0 / 16},
     {1.0 / 16, 2.0 / 16, 1.0 / 16}},
    /* Radioactive contamination: diffusion + wind drift to the east
       (larger weight on the west neighbour) + 4% decay (sum = 0.96) */
    {{0.09, 0.06, 0.03},
     {0.20, 0.34, 0.06},
     {0.09, 0.06, 0.03}},
    /* Shock wave overpressure: spreading with strong damping (sum = 0.96) */
    {{0.05, 0.10, 0.05},
     {0.10, 0.36, 0.10},
     {0.05, 0.10, 0.05}}};

/* Cell (r,c,f). Rows include halo rows: row 0 = upper halo,
   rows 1..local = owned rows, row local+1 = lower halo. */
#define IDX(r, c, f) ((((size_t)(r)) * N + (c)) * NF + (f))

static inline double wtime(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}

static void parse_args(int argc, char **argv, int *N, int *iters) {
    *N = (argc > 1) ? atoi(argv[1]) : DEFAULT_N;
    *iters = (argc > 2) ? atoi(argv[2]) : DEFAULT_ITERS;
    if (*N < 4 || *iters < 1) {
        fprintf(stderr, "Usage: %s [N>=4] [iterations>=1]\n", argv[0]);
        exit(1);
    }
}

/* Detonation at the centre of the global grid. row_start = first global
   row owned by this process, local_rows = number of owned rows. */
static void init_source(double *a, int N, int row_start, int local_rows) {
    int g = N / 2;
    if (g >= row_start && g < row_start + local_rows) {
        int lr = g - row_start + 1;
        a[IDX(lr, N / 2, F_HEAT)] = 1000.0;
        a[IDX(lr, N / 2, F_RAD)] = 500.0;
        a[IDX(lr, N / 2, F_SHOCK)] = 2000.0;
    }
}

/* Convolve one (local) row r of `in` into `out`. Needs rows r-1..r+1. */
static inline void conv_row(const double *in, double *out, int r, int N) {
    const double *up = in + (size_t)(r - 1) * N * NF;
    const double *mid = in + (size_t)r * N * NF;
    const double *dn = in + (size_t)(r + 1) * N * NF;
    const double *rows[3] = {up, mid, dn};
    double *o = out + (size_t)r * N * NF;
    for (int c = 0; c < N; c++) {
        int hasL = (c > 0), hasR = (c < N - 1);
        for (int f = 0; f < NF; f++) {
            double s = 0.0;
            for (int i = 0; i < 3; i++) {
                if (hasL) s += K[f][i][0] * rows[i][(size_t)(c - 1) * NF + f];
                s += K[f][i][1] * rows[i][(size_t)c * NF + f];
                if (hasR) s += K[f][i][2] * rows[i][(size_t)(c + 1) * NF + f];
            }
            o[(size_t)c * NF + f] = s;
        }
    }
}

/* Sum of each field over the owned rows (used as correctness checksum). */
static void local_sums(const double *a, int N, int local_rows, double s[NF]) {
    for (int f = 0; f < NF; f++) s[f] = 0.0;
    for (int r = 1; r <= local_rows; r++)
        for (int c = 0; c < N; c++)
            for (int f = 0; f < NF; f++) s[f] += a[IDX(r, c, f)];
}

static void print_result(const char *mode, int N, int iters, int procs,
                         int threads, double t, const double s[NF]) {
    printf("RESULT mode=%s N=%d iters=%d procs=%d threads=%d time=%.6f "
           "heat=%.10e rad=%.10e shock=%.10e\n",
           mode, N, iters, procs, threads, t, s[F_HEAT], s[F_RAD], s[F_SHOCK]);
}

#endif
