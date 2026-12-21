// Lab 1 - heat diffusion as repeated 3x3 convolution (padding value 30, stride 1).
// One program runs the sequential version and three OpenMP versions, checks that every parallel
// result is bit-identical to the sequential one, and appends all timings to a CSV file.
#include <omp.h>

#include <algorithm>
#include <cstdlib>
#include <sstream>

#include "loader.hpp"

constexpr double K00 = 0.05, K01 = 0.1, K02 = 0.05;
constexpr double K10 = 0.1,  K11 = 0.4, K12 = 0.1;
constexpr double K20 = 0.05, K21 = 0.1, K22 = 0.05;
static const double KERNEL[3][3] = {{K00, K01, K02}, {K10, K11, K12}, {K20, K21, K22}};
constexpr double PADDING_VALUE = 30.0;

struct Work {                       // two (n+2) x (n+2) buffers, reused by every version
    std::vector<double> a, b;
    explicit Work(int n) : a((size_t)(n + 2) * (n + 2), 0.0), b((size_t)(n + 2) * (n + 2), 0.0) {}
};

// ---------------------------------------------------------------- naive cell (sequential, Par1)
// Every neighbour is tested against the border; outside cells read PADDING_VALUE.
static inline double compute_cell(const double* A, int n, int row, int col) {
    double sum = 0.0;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) {
            const int r = row + i - 1, c = col + j - 1;
            const double v = (r < 0 || r >= n || c < 0 || c >= n) ? PADDING_VALUE : A[(size_t)r * n + c];
            sum += KERNEL[i][j] * v;
        }
    return sum;
}

// ---------------------------------------------------------------- padded row (Par2, Par3)
// `up` points to the first element of the padded row above the output row. The sum is written
// in the same order as in compute_cell, so the results are bit-identical.
static inline void conv_row(const double* __restrict up, double* __restrict out, int len, int S) {
    const double* mid = up + S;
    const double* dn = mid + S;
#pragma omp simd
    for (int j = 0; j < len; ++j)
        out[j] = K00 * up[j] + K01 * up[j + 1] + K02 * up[j + 2]
               + K10 * mid[j] + K11 * mid[j + 1] + K12 * mid[j + 2]
               + K20 * dn[j] + K21 * dn[j + 1] + K22 * dn[j + 2];
}

static void to_padded(const double* in, double* p, int n) {
    const int S = n + 2;
#pragma omp parallel for schedule(static)
    for (int i = 0; i < S; ++i)
        for (int j = 0; j < S; ++j)
            p[(size_t)i * S + j] =
                (i == 0 || i == S - 1 || j == 0 || j == S - 1) ? PADDING_VALUE : in[(size_t)(i - 1) * n + (j - 1)];
}

static void from_padded(const double* p, double* out, int n) {
    const int S = n + 2;
#pragma omp parallel for schedule(static)
    for (int i = 0; i < n; ++i)
        std::memcpy(out + (size_t)i * n, p + (size_t)(i + 1) * S + 1, (size_t)n * sizeof(double));
}

// Each run_* returns the time of the iterations only (no file reading, no layout conversion).

static double run_seq(const double* in, double* out, Work& w, int n, int iters) {
    double *cur = w.a.data(), *nxt = w.b.data();
    std::memcpy(cur, in, (size_t)n * n * sizeof(double));
    const double t0 = omp_get_wtime();
    for (int it = 0; it < iters; ++it) {
        for (int i = 0; i < n; ++i)
            for (int j = 0; j < n; ++j) nxt[(size_t)i * n + j] = compute_cell(cur, n, i, j);
        std::swap(cur, nxt);
    }
    const double t = omp_get_wtime() - t0;
    std::memcpy(out, cur, (size_t)n * n * sizeof(double));
    return t;
}

// Par1: same cell function, collapse(2) over (i, j), static schedule, one parallel region per iteration.
static double run_par1(const double* in, double* out, Work& w, int n, int iters) {
    double *cur = w.a.data(), *nxt = w.b.data();
    std::memcpy(cur, in, (size_t)n * n * sizeof(double));
    const double t0 = omp_get_wtime();
    for (int it = 0; it < iters; ++it) {
#pragma omp parallel for schedule(static) collapse(2)
        for (int i = 0; i < n; ++i)
            for (int j = 0; j < n; ++j) nxt[(size_t)i * n + j] = compute_cell(cur, n, i, j);
        std::swap(cur, nxt);
    }
    const double t = omp_get_wtime() - t0;
    std::memcpy(out, cur, (size_t)n * n * sizeof(double));
    return t;
}

// Par2: padded buffers (no border tests), SIMD inner loop, rows split statically,
// a single parallel region for all iterations (one barrier per iteration).
static double run_par2(const double* in, double* out, Work& w, int n, int iters) {
    const int S = n + 2;
    to_padded(in, w.a.data(), n);
    to_padded(in, w.b.data(), n);
    const double t0 = omp_get_wtime();
#pragma omp parallel
    {
        double *cur = w.a.data(), *nxt = w.b.data();
        for (int it = 0; it < iters; ++it) {
#pragma omp for schedule(static)
            for (int i = 0; i < n; ++i)
                conv_row(cur + (size_t)i * S, nxt + (size_t)(i + 1) * S + 1, n, S);
            std::swap(cur, nxt);
        }
    }
    const double t = omp_get_wtime() - t0;
    from_padded((iters % 2) ? w.b.data() : w.a.data(), out, n);
    return t;
}

// Par3: padded buffers, 2-D tiles (TILE_H x TILE_W) distributed with a dynamic schedule.
#ifndef TILE_H
#define TILE_H 16
#endif
#ifndef TILE_W
#define TILE_W 1024
#endif
static double run_par3(const double* in, double* out, Work& w, int n, int iters) {
    const int S = n + 2;
    to_padded(in, w.a.data(), n);
    to_padded(in, w.b.data(), n);
    const double t0 = omp_get_wtime();
#pragma omp parallel
    {
        double *cur = w.a.data(), *nxt = w.b.data();
        for (int it = 0; it < iters; ++it) {
#pragma omp for schedule(dynamic) collapse(2)
            for (int ti = 0; ti < n; ti += TILE_H)
                for (int tj = 0; tj < n; tj += TILE_W) {
                    const int i1 = std::min(ti + TILE_H, n), len = std::min(TILE_W, n - tj);
                    for (int i = ti; i < i1; ++i)
                        conv_row(cur + (size_t)i * S + tj, nxt + (size_t)(i + 1) * S + 1 + tj, len, S);
                }
            std::swap(cur, nxt);
        }
    }
    const double t = omp_get_wtime() - t0;
    from_padded((iters % 2) ? w.b.data() : w.a.data(), out, n);
    return t;
}

struct Version {
    const char* name;
    double (*fn)(const double*, double*, Work&, int, int);
};

int main(int argc, char** argv) {
    try {
        std::string input, csv_path = "results_omp.csv", save;
        int n = 4000, iters = 100, repeat = 5;
        std::vector<int> threads = {1, 2, 4};
        for (int i = 1; i < argc; ++i) {
            const std::string a = argv[i];
            auto next = [&]() -> std::string {
                if (i + 1 >= argc) throw std::runtime_error("missing value after " + a);
                return argv[++i];
            };
            if (a == "--input") input = next();
            else if (a == "--n") n = std::atoi(next().c_str());
            else if (a == "--iters") iters = std::atoi(next().c_str());
            else if (a == "--repeat") repeat = std::atoi(next().c_str());
            else if (a == "--csv") csv_path = next();
            else if (a == "--save") save = next();
            else if (a == "--threads") {
                threads.clear();
                std::stringstream ss(next());
                std::string tok;
                while (std::getline(ss, tok, ',')) threads.push_back(std::atoi(tok.c_str()));
            } else throw std::runtime_error("unknown option " + a);
        }
        if (n < 1 || n > 20000 || iters < 1 || repeat < 1 || threads.empty())
            throw std::runtime_error("invalid --n / --iters / --repeat / --threads");
        for (int t : threads) if (t < 1) throw std::runtime_error("thread counts must be >= 1");

        std::vector<double> in = load_map(input, n);
        std::vector<double> ref((size_t)n * n), out((size_t)n * n);
        Work w(n);
        std::printf("n=%d iterations=%d repeat=%d input=%s\n", n, iters, repeat,
                    input.empty() ? "synthetic" : input.c_str());

        FILE* csv = std::fopen(csv_path.c_str(), "w");
        if (!csv) throw std::runtime_error("cannot write " + csv_path);
        std::fprintf(csv, "threads,run,version,seconds,identical\n");

        const Version par[3] = {{"par1", run_par1}, {"par2", run_par2}, {"par3", run_par3}};
        bool all_same = true;
        omp_set_num_threads(1);
        run_par2(in.data(), out.data(), w, n, 1);            // warm-up: touch every page once
        for (int run = 1; run <= repeat; ++run) {
            const double ts = run_seq(in.data(), ref.data(), w, n, iters);
            std::fprintf(csv, "1,%d,seq,%.6f,yes\n", run, ts);
            std::printf("run %d  seq             %8.4f s\n", run, ts);
            for (int t : threads) {
                omp_set_num_threads(t);
                for (const Version& v : par) {
                    const double tp = v.fn(in.data(), out.data(), w, n, iters);
                    const bool same = std::memcmp(ref.data(), out.data(), ref.size() * sizeof(double)) == 0;
                    all_same &= same;
                    std::fprintf(csv, "%d,%d,%s,%.6f,%s\n", t, run, v.name, tp, same ? "yes" : "NO");
                    std::printf("run %d  %s  t=%-3d  %8.4f s  speedup %5.2f  identical=%s\n", run, v.name, t,
                                tp, ts / tp, same ? "yes" : "NO");
                    std::fflush(stdout);
                }
            }
            std::fflush(csv);
        }
        std::fclose(csv);
        double sum = 0, mx = 0;
        for (double x : ref) { sum += x; mx = std::max(mx, x); }
        std::printf("checksum sum=%.17g max=%.17g\n", sum, mx);
        save_map(save, ref.data(), ref.size());
        std::printf(all_same ? "ALL RESULTS IDENTICAL TO SEQUENTIAL\n" : "WARNING: MISMATCH FOUND\n");
        return all_same ? 0 : 2;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
}
