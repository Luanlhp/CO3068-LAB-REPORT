/*
 * sync_mpi.c - SYNCHRONOUS hybrid MPI + OpenMP simulation.
 *
 * - The grid is split into horizontal blocks of rows (one block per MPI rank).
 * - Every time step: (1) blocking halo exchange (MPI_Sendrecv) with the upper
 *   and lower neighbours, (2) ONLY AFTER the exchange completes, compute all
 *   owned rows with OpenMP threads. Communication and computation do not overlap.
 */
#include <mpi.h>
#include <omp.h>
#include "common.h"

int main(int argc, char **argv) {
    int provided, rank, size;
    MPI_Init_thread(&argc, &argv, MPI_THREAD_FUNNELED, &provided);
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &size);

    int N, iters;
    parse_args(argc, argv, &N, &iters);
    if (N < size) {
        if (rank == 0) fprintf(stderr, "N must be >= number of processes\n");
        MPI_Abort(MPI_COMM_WORLD, 1);
    }

    int base = N / size, rem = N % size;
    int local = base + (rank < rem ? 1 : 0);
    int start = rank * base + (rank < rem ? rank : rem);
    int up = (rank > 0) ? rank - 1 : MPI_PROC_NULL;
    int down = (rank < size - 1) ? rank + 1 : MPI_PROC_NULL;
    int rowlen = N * NF;

    size_t sz = (size_t)(local + 2) * N * NF;
    double *a = calloc(sz, sizeof(double));
    double *b = calloc(sz, sizeof(double));
    if (!a || !b) { fprintf(stderr, "Out of memory\n"); MPI_Abort(MPI_COMM_WORLD, 1); }

    init_source(a, N, start, local);

    MPI_Barrier(MPI_COMM_WORLD);
    double t0 = wtime();

    for (int it = 0; it < iters; it++) {
        /* tag 0: data moving downwards, tag 1: data moving upwards */
        MPI_Sendrecv(a + (size_t)local * rowlen, rowlen, MPI_DOUBLE, down, 0,
                     a, rowlen, MPI_DOUBLE, up, 0,
                     MPI_COMM_WORLD, MPI_STATUS_IGNORE);
        MPI_Sendrecv(a + (size_t)1 * rowlen, rowlen, MPI_DOUBLE, up, 1,
                     a + (size_t)(local + 1) * rowlen, rowlen, MPI_DOUBLE, down, 1,
                     MPI_COMM_WORLD, MPI_STATUS_IGNORE);

        #pragma omp parallel for schedule(static)
        for (int r = 1; r <= local; r++) conv_row(a, b, r, N);

        double *tmp = a; a = b; b = tmp;
    }

    MPI_Barrier(MPI_COMM_WORLD);
    double t = wtime() - t0, tmax;
    MPI_Reduce(&t, &tmax, 1, MPI_DOUBLE, MPI_MAX, 0, MPI_COMM_WORLD);

    double s[NF], gs[NF];
    local_sums(a, N, local, s);
    MPI_Reduce(s, gs, NF, MPI_DOUBLE, MPI_SUM, 0, MPI_COMM_WORLD);

    if (rank == 0) print_result("sync", N, iters, size, omp_get_max_threads(), tmax, gs);

    free(a); free(b);
    MPI_Finalize();
    return 0;
}
