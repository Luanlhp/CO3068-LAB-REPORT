// Parallel version 1: 1-D row blocks, blocking MPI_Send / MPI_Recv halo exchange,
// MPI_Barrier + MPI_Reduce every step, MPI_Bcast stop signal.
#include "mpi_common.hpp"

// Even ranks send first, odd ranks receive first: no cyclic wait, so no deadlock.
static void shift(const double* send, int dst, double* recv, int src, int n, int tag, int rank) {
    if (rank % 2 == 0) {
        MPI_Send(send, n, MPI_DOUBLE, dst, tag, MPI_COMM_WORLD);
        MPI_Recv(recv, n, MPI_DOUBLE, src, tag, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
    } else {
        MPI_Recv(recv, n, MPI_DOUBLE, src, tag, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
        MPI_Send(send, n, MPI_DOUBLE, dst, tag, MPI_COMM_WORLD);
    }
}

int main(int argc, char** argv) {
    MPI_Init(&argc, &argv);
    int rank, size;
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &size);
    try {
        const Params p = parse_args(argc, argv);
        const Coef c(p);
        const int n = p.n;
        if (size > n) die("more processes than rows");
        std::vector<double> map;
        if (rank == 0) map = load_map(p);

        MPI_Barrier(MPI_COMM_WORLD);
        const double t0 = MPI_Wtime();
        Rows rows(n, size, rank);
        const int h = rows.h();
        Block cur(h, n), nxt(h, n);
        rows.scatter(map, cur);
        const int up = rank > 0 ? rank - 1 : MPI_PROC_NULL;          // north neighbour
        const int down = rank < size - 1 ? rank + 1 : MPI_PROC_NULL; // south neighbour

        double compute = 0;
        long long clean = 0, local = count_block(cur);
        MPI_Reduce(&local, &clean, 1, MPI_LONG_LONG, MPI_SUM, 0, MPI_COMM_WORLD);
        int step = 0, stop = (p.steps == 0);
        while (!stop) {
            shift(cur.row(0), up, cur.row(h), down, n, 0, rank);       // my top row goes north
            shift(cur.row(h - 1), down, cur.row(-1), up, n, 1, rank);  // my bottom row goes south

            const double a = MPI_Wtime();
            update_region(cur, nxt, 0, h, 0, n, c);
            local = count_block(nxt);
            cur.a.swap(nxt.a);
            compute += MPI_Wtime() - a;

            MPI_Barrier(MPI_COMM_WORLD);
            MPI_Reduce(&local, &clean, 1, MPI_LONG_LONG, MPI_SUM, 0, MPI_COMM_WORLD);
            ++step;
            if (rank == 0) {
                if (!p.quiet) std::printf("step %3d  uncontaminated cells: %lld\n", step, clean);
                stop = (step >= p.steps);
            }
            MPI_Bcast(&stop, 1, MPI_INT, 0, MPI_COMM_WORLD);
        }
        rows.gather(cur, map);
        const double total = MPI_Wtime() - t0;
        double max_compute = 0;
        MPI_Reduce(&compute, &max_compute, 1, MPI_DOUBLE, MPI_MAX, 0, MPI_COMM_WORLD);
        if (rank == 0) {
            save_map(p.output, map);
            print_result("blocking", size, p, total, max_compute, clean, map);
        }
    } catch (const std::exception& e) {
        die(e.what());
    }
    MPI_Finalize();
}
