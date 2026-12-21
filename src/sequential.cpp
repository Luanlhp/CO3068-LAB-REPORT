// Sequential reference implementation.
#include "common.hpp"

int main(int argc, char** argv) {
    try {
        const Params p = parse_args(argc, argv);
        const Coef c(p);
        std::vector<double> map = load_map(p);
        const int n = p.n;

        const double t0 = now();
        Block cur(n, n), nxt(n, n);                 // halo stays zero (zero padding)
        for (int i = 0; i < n; ++i) std::memcpy(cur.row(i), &map[(size_t)i * n], n * sizeof(double));

        double compute = 0;
        long long clean = count_block(cur);
        for (int step = 1; step <= p.steps; ++step) {
            const double a = now();
            update_region(cur, nxt, 0, n, 0, n, c);
            clean = count_block(nxt);
            cur.a.swap(nxt.a);
            compute += now() - a;
            if (!p.quiet) std::printf("step %3d  uncontaminated cells: %lld\n", step, clean);
        }
        for (int i = 0; i < n; ++i) std::memcpy(&map[(size_t)i * n], cur.row(i), n * sizeof(double));
        const double total = now() - t0;

        save_map(p.output, map);
        print_result("sequential", 1, p, total, compute, clean, map);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
}
