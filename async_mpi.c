/*
 * async_mpi.c - ASYNCHRONOUS hybrid MPI + OpenMP simulation.
 *
 * Same decomposition as sync_mpi.c, but uses non-blocking communication to
 * overlap communication with computation:
 *   1. post MPI_Irecv / MPI_Isend for the halo rows;
 *   2. while messages are in flight, compute the INTERIOR rows (2..local-1),
 *      which do not depend on the halos (OpenMP threads);
 *   3. MPI_Waitall, then compute the two BOUNDARY rows (1 and local).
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

    MPI_Request req[4];

    MPI_Barrier(MPI_COMM_WORLD);
    double t0 = wtime();

    for (int it = 0; it < iters; it++) {
        /* 1. start non-blocking halo exchange */
        MPI_Irecv(a, rowlen, MPI_DOUBLE, up, 0, MPI_COMM_WORLD, &req[0]);
        MPI_Irecv(a + (size_t)(local + 1) * rowlen, rowlen, MPI_DOUBLE, down, 1,
                  MPI_COMM_WORLD, &req[1]);
        MPI_Isend(a + (size_t)local * rowlen, rowlen, MPI_DOUBLE, down, 0,
                  MPI_COMM_WORLD, &req[2]);
        MPI_Isend(a + (size_t)1 * rowlen, rowlen, MPI_DOUBLE, up, 1,
                  MPI_COMM_WORLD, &req[3]);

        /* 2. overlap: interior rows need no halo data */
        #pragma omp parallel for schedule(static)
        for (int r = 2; r <= local - 1; r++) conv_row(a, b, r, N);

        /* 3. wait for halos, then boundary rows */
        MPI_Waitall(4, req, MPI_STATUSES_IGNORE);
        conv_row(a, b, 1, N);
        if (local >= 2) conv_row(a, b, local, N);

        double *tmp = a; a = b; b = tmp;
    }

    MPI_Barrier(MPI_COMM_WORLD);
    double t = wtime() - t0, tmax;
    MPI_Reduce(&t, &tmax, 1, MPI_DOUBLE, MPI_MAX, 0, MPI_COMM_WORLD);

    double s[NF], gs[NF];
    local_sums(a, N, local, s);
    MPI_Reduce(s, gs, NF, MPI_DOUBLE, MPI_SUM, 0, MPI_COMM_WORLD);

    if (rank == 0) print_result("async", N, iters, size, omp_get_max_threads(), tmax, gs);

    free(a); free(b);
    MPI_Finalize();
    return 0;
}
