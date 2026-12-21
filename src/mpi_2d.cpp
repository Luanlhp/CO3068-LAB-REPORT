// Parallel version 3: 2-D block decomposition on a Cartesian communicator,
// non-blocking halo exchange, derived datatype for the column halos.
#include "mpi_common.hpp"

int main(int argc, char** argv) {
    MPI_Init(&argc, &argv);
    int size, rank;
    MPI_Comm_size(MPI_COMM_WORLD, &size);
    try {
        const Params p = parse_args(argc, argv);
        const Coef c(p);
        const int n = p.n;
        int dims[2] = {0, 0}, periods[2] = {0, 0};
        MPI_Dims_create(size, 2, dims);
        if (dims[0] > n || dims[1] > n) die("too many processes for this grid");
        MPI_Comm cart;
        MPI_Cart_create(MPI_COMM_WORLD, 2, dims, periods, 0, &cart);
        MPI_Comm_rank(cart, &rank);
        int north, south, west, east;
        MPI_Cart_shift(cart, 0, 1, &north, &south);
        MPI_Cart_shift(cart, 1, 1, &west, &east);

        std::vector<double> map;
        if (rank == 0) map = load_map(p);

        MPI_Barrier(cart);
        const double t0 = MPI_Wtime();

        // Block of every rank: origin (r0, c0), size h x w.
        std::vector<int> r0(size), c0(size), hs(size), ws(size), cnt(size), dsp(size);
        for (int r = 0, off = 0; r < size; ++r) {
            int xy[2];
            MPI_Cart_coords(cart, r, 2, xy);
            r0[r] = part_begin(n, dims[0], xy[0]); hs[r] = part_size(n, dims[0], xy[0]);
            c0[r] = part_begin(n, dims[1], xy[1]); ws[r] = part_size(n, dims[1], xy[1]);
            cnt[r] = hs[r] * ws[r]; dsp[r] = off; off += cnt[r];
        }
        const int h = hs[rank], w = ws[rank];
        Block cur(h, w), nxt(h, w);
        std::vector<double> mine((size_t)cnt[rank]), packed;
        if (rank == 0) {
            packed.resize((size_t)n * n);
            for (int r = 0; r < size; ++r)
                for (int i = 0; i < hs[r]; ++i)
                    std::memcpy(&packed[dsp[r] + (size_t)i * ws[r]], &map[(size_t)(r0[r] + i) * n + c0[r]],
                                ws[r] * sizeof(double));
        }
        MPI_Scatterv(packed.data(), cnt.data(), dsp.data(), MPI_DOUBLE,
                     mine.data(), cnt[rank], MPI_DOUBLE, 0, cart);
        for (int i = 0; i < h; ++i) std::memcpy(cur.row(i), &mine[(size_t)i * w], w * sizeof(double));

        MPI_Datatype column;
        MPI_Type_vector(h, 1, cur.stride, MPI_DOUBLE, &column);
        MPI_Type_commit(&column);

        double compute = 0;
        std::vector<long long> local(p.steps + 1), global(p.steps + 1);
        local[0] = count_block(cur);
        for (int step = 1; step <= p.steps; ++step) {
            MPI_Request req[8];
            MPI_Irecv(cur.row(-1),    w, MPI_DOUBLE, north, 1, cart, &req[0]);
            MPI_Irecv(cur.row(h),     w, MPI_DOUBLE, south, 0, cart, &req[1]);
            MPI_Irecv(cur.row(0) - 1, 1, column,     west,  3, cart, &req[2]);
            MPI_Irecv(cur.row(0) + w, 1, column,     east,  2, cart, &req[3]);
            MPI_Isend(cur.row(0),         w, MPI_DOUBLE, north, 0, cart, &req[4]);
            MPI_Isend(cur.row(h - 1),     w, MPI_DOUBLE, south, 1, cart, &req[5]);
            MPI_Isend(cur.row(0),         1, column,     west,  2, cart, &req[6]);
            MPI_Isend(cur.row(0) + w - 1, 1, column,     east,  3, cart, &req[7]);

            double a = MPI_Wtime();
            update_region(cur, nxt, 1, h - 1, 1, w - 1, c);      // interior
            compute += MPI_Wtime() - a;

            MPI_Waitall(8, req, MPI_STATUSES_IGNORE);

            a = MPI_Wtime();
            update_region(cur, nxt, 0, 1, 0, w, c);              // top row
            if (h > 1) update_region(cur, nxt, h - 1, h, 0, w, c); // bottom row
            update_region(cur, nxt, 1, h - 1, 0, 1, c);          // left column
            if (w > 1) update_region(cur, nxt, 1, h - 1, w - 1, w, c); // right column
            local[step] = count_block(nxt);
            cur.a.swap(nxt.a);
            compute += MPI_Wtime() - a;
        }
        MPI_Reduce(local.data(), global.data(), p.steps + 1, MPI_LONG_LONG, MPI_SUM, 0, cart);

        for (int i = 0; i < h; ++i) std::memcpy(&mine[(size_t)i * w], cur.row(i), w * sizeof(double));
        MPI_Gatherv(mine.data(), cnt[rank], MPI_DOUBLE,
                    packed.data(), cnt.data(), dsp.data(), MPI_DOUBLE, 0, cart);
        if (rank == 0)
            for (int r = 0; r < size; ++r)
                for (int i = 0; i < hs[r]; ++i)
                    std::memcpy(&map[(size_t)(r0[r] + i) * n + c0[r]], &packed[dsp[r] + (size_t)i * ws[r]],
                                ws[r] * sizeof(double));
        const double total = MPI_Wtime() - t0;
        double max_compute = 0;
        MPI_Reduce(&compute, &max_compute, 1, MPI_DOUBLE, MPI_MAX, 0, cart);
        if (rank == 0) {
            if (!p.quiet)
                for (int s = 1; s <= p.steps; ++s)
                    std::printf("step %3d  uncontaminated cells: %lld\n", s, global[s]);
            save_map(p.output, map);
            print_result("2d", size, p, total, max_compute, global[p.steps], map);
        }
        MPI_Type_free(&column);
        MPI_Comm_free(&cart);
    } catch (const std::exception& e) {
        die(e.what());
    }
    MPI_Finalize();
}
