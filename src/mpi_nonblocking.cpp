// Parallel version 2: 1-D row blocks, MPI_Isend / MPI_Irecv with computation /
// communication overlap, no per-step barrier, one batched MPI_Reduce for the counts.
#include "mpi_common.hpp"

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
        const int up = rank > 0 ? rank - 1 : MPI_PROC_NULL;
        const int down = rank < size - 1 ? rank + 1 : MPI_PROC_NULL;

        double compute = 0;
        std::vector<long long> local(p.steps + 1), global(p.steps + 1);
        local[0] = count_block(cur);
        for (int step = 1; step <= p.steps; ++step) {
            MPI_Request req[4];
            MPI_Irecv(cur.row(-1), n, MPI_DOUBLE, up,   1, MPI_COMM_WORLD, &req[0]);
            MPI_Irecv(cur.row(h),  n, MPI_DOUBLE, down, 0, MPI_COMM_WORLD, &req[1]);
            MPI_Isend(cur.row(0),     n, MPI_DOUBLE, up,   0, MPI_COMM_WORLD, &req[2]);
            MPI_Isend(cur.row(h - 1), n, MPI_DOUBLE, down, 1, MPI_COMM_WORLD, &req[3]);

            double a = MPI_Wtime();
            update_region(cur, nxt, 1, h - 1, 0, n, c);          // interior needs no halo
            compute += MPI_Wtime() - a;

            MPI_Waitall(4, req, MPI_STATUSES_IGNORE);

            a = MPI_Wtime();
            update_region(cur, nxt, 0, 1, 0, n, c);              // first row
            if (h > 1) update_region(cur, nxt, h - 1, h, 0, n, c); // last row
            local[step] = count_block(nxt);
            cur.a.swap(nxt.a);
            compute += MPI_Wtime() - a;
        }
        MPI_Reduce(local.data(), global.data(), p.steps + 1, MPI_LONG_LONG, MPI_SUM, 0, MPI_COMM_WORLD);
        rows.gather(cur, map);
        const double total = MPI_Wtime() - t0;
        double max_compute = 0;
        MPI_Reduce(&compute, &max_compute, 1, MPI_DOUBLE, MPI_MAX, 0, MPI_COMM_WORLD);
        if (rank == 0) {
            if (!p.quiet)
                for (int s = 1; s <= p.steps; ++s)
                    std::printf("step %3d  uncontaminated cells: %lld\n", s, global[s]);
            save_map(p.output, map);
            print_result("nonblocking", size, p, total, max_compute, global[p.steps], map);
        }
    } catch (const std::exception& e) {
        die(e.what());
    }
    MPI_Finalize();
}
