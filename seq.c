/* seq.c - Sequential simulation (baseline). */
#include "common.h"

int main(int argc, char **argv) {
    int N, iters;
    parse_args(argc, argv, &N, &iters);

    size_t sz = (size_t)(N + 2) * N * NF;
    double *a = calloc(sz, sizeof(double));
    double *b = calloc(sz, sizeof(double));
    if (!a || !b) { fprintf(stderr, "Out of memory\n"); return 1; }

    init_source(a, N, 0, N);

    double t0 = wtime();
    for (int it = 0; it < iters; it++) {
        for (int r = 1; r <= N; r++) conv_row(a, b, r, N);
        double *tmp = a; a = b; b = tmp;
    }
    double t = wtime() - t0;

    double s[NF];
    local_sums(a, N, N, s);
    print_result("seq", N, iters, 1, 1, t, s);
    free(a); free(b);
    return 0;
}
