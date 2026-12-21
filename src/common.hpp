// Shared model parameters, stencil kernel and I/O for all versions.
#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

struct Params {
    int n = 4000;                      // grid is n x n
    int steps = 100;                   // 100 steps of dt = 1 s
    double D = 1000.0, k = 1e-4, lambda = 3e-5;
    double ux = 3.3, uy = 1.4;         // West->East, North->South
    double dx = std::sqrt(10.0e6);     // one cell = 10 km^2 -> side in metres
    double dy = std::sqrt(10.0e6);
    double dt = 1.0;
    std::string input, output;         // input empty -> synthetic map
    bool quiet = false;
};

inline Params parse_args(int argc, char** argv) {
    Params p;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() -> const char* {
            if (i + 1 >= argc) throw std::runtime_error("missing value after " + a);
            return argv[++i];
        };
        if      (a == "--input")  p.input  = next();
        else if (a == "--output") p.output = next();
        else if (a == "--n")      p.n      = std::atoi(next());
        else if (a == "--steps")  p.steps  = std::atoi(next());
        else if (a == "--dt")     p.dt     = std::atof(next());
        else if (a == "--dx")     p.dx = p.dy = std::atof(next());
        else if (a == "--quiet")  p.quiet  = true;
        else throw std::runtime_error("unknown option " + a);
    }
    if (p.n < 1 || p.n > 40000 || p.steps < 0 || p.dx <= 0 || p.dt <= 0)
        throw std::runtime_error("invalid --n / --steps / --dx / --dt");
    double limit = 1.0 / (2 * p.D * (1 / (p.dx * p.dx) + 1 / (p.dy * p.dy)) +
                          p.ux / p.dx + p.uy / p.dy + p.lambda + p.k);
    if (p.dt > limit) throw std::runtime_error("dt violates the explicit stability limit");
    return p;
}

// Precomputed constants. Every version uses exactly this arithmetic.
struct Coef {
    double cx, cy, lx, ly, D, decay, dt;
    explicit Coef(const Params& p)
        : cx(p.ux / p.dx), cy(p.uy / p.dy), lx(1.0 / (p.dx * p.dx)), ly(1.0 / (p.dy * p.dy)),
          D(p.D), decay(p.lambda + p.k), dt(p.dt) {}
};

// Update `len` cells of one row. cur[-1] and cur[len] must be readable (halo).
inline void update_row(const double* __restrict north, const double* __restrict cur,
                       const double* __restrict south, double* __restrict out,
                       int len, const Coef& c) {
    for (int j = 0; j < len; ++j) {
        const double v = cur[j], w = cur[j - 1], e = cur[j + 1], no = north[j], so = south[j];
        const double adv = c.cx * (v - w) + c.cy * (v - no);              // upwind
        const double lap = c.lx * (e - 2.0 * v + w) + c.ly * (so - 2.0 * v + no);
        out[j] = v + c.dt * (c.D * lap - adv - c.decay * v);
    }
}

// Number of cells that are exactly zero (uncontaminated).
inline long long count_clean(const double* row, int len) {
    long long z = 0;
    for (int j = 0; j < len; ++j) z += (row[j] == 0.0);
    return z;
}

// An h x w block surrounded by one layer of halo cells, initially all zero.
struct Block {
    int h, w, stride;
    std::vector<double> a;
    Block(int h_, int w_) : h(h_), w(w_), stride(w_ + 2), a((size_t)(h_ + 2) * (w_ + 2), 0.0) {}
    // i in [-1, h], returns pointer to column 0 of row i
    double* row(int i) { return a.data() + (size_t)(i + 1) * stride + 1; }
};

// Update cells [i0,i1) x [j0,j1) of `cur` into `nxt`.
inline void update_region(Block& cur, Block& nxt, int i0, int i1, int j0, int j1, const Coef& c) {
    if (j1 <= j0) return;
    for (int i = i0; i < i1; ++i)
        update_row(cur.row(i - 1) + j0, cur.row(i) + j0, cur.row(i + 1) + j0,
                   nxt.row(i) + j0, j1 - j0, c);
}

inline long long count_block(Block& b) {
    long long z = 0;
    for (int i = 0; i < b.h; ++i) z += count_clean(b.row(i), b.w);
    return z;
}

// Synthetic test map: clean background with a few contaminated discs.
inline std::vector<double> synthetic_map(int n) {
    std::vector<double> g((size_t)n * n, 0.0);
    const double spot[5][4] = {{0.50, 0.50, 0.08, 1000}, {0.20, 0.30, 0.04, 600},
                               {0.75, 0.20, 0.03, 800},  {0.30, 0.80, 0.05, 400},
                               {0.999, 0.999, 0.02, 500}};
    for (auto& s : spot) {
        double ci = s[0] * n, cj = s[1] * n, r = std::max(1.0, s[2] * n);
        for (int i = std::max(0, int(ci - r)); i < std::min(n, int(ci + r) + 1); ++i)
            for (int j = std::max(0, int(cj - r)); j < std::min(n, int(cj + r) + 1); ++j) {
                double d2 = (i - ci) * (i - ci) + (j - cj) * (j - cj);
                if (d2 <= r * r) g[(size_t)i * n + j] = s[3] * (1.0 - d2 / (r * r)) + 1.0;
            }
    }
    return g;
}

// Loads an n x n map. Accepts: text/CSV (separators: space, tab, newline, ',' ';';
// optionally preceded by "n n"), raw binary float64 or float32, row-major.
inline std::vector<double> load_map(const Params& p) {
    if (p.input.empty()) return synthetic_map(p.n);
    FILE* f = std::fopen(p.input.c_str(), "rb");
    if (!f) throw std::runtime_error("cannot open " + p.input);
    std::fseek(f, 0, SEEK_END);
    long size = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    std::vector<char> buf((size_t)size + 1, 0);
    size_t got = std::fread(buf.data(), 1, (size_t)size, f);
    std::fclose(f);
    if (got != (size_t)size) throw std::runtime_error("short read on " + p.input);

    const size_t cells = (size_t)p.n * p.n;
    bool binary = false;
    for (long i = 0; i < std::min(size, 65536L); ++i) {
        unsigned char ch = buf[i];
        if (ch < 9 || (ch > 13 && ch < 32) || ch > 126) {
            if (i < 3 && (unsigned char)buf[0] == 0xEF) continue;  // UTF-8 BOM
            binary = true;
            break;
        }
    }
    std::vector<double> g;
    if (binary) {
        if ((size_t)size == cells * sizeof(double)) {
            g.resize(cells);
            std::memcpy(g.data(), buf.data(), (size_t)size);
        } else if ((size_t)size == cells * sizeof(float)) {
            g.resize(cells);
            const float* src = reinterpret_cast<const float*>(buf.data());
            for (size_t i = 0; i < cells; ++i) g[i] = src[i];
        } else {
            throw std::runtime_error("binary file of " + std::to_string(size) +
                                     " bytes is not n*n float64 or float32");
        }
    } else {
        g.reserve(cells + 2);
        const char* s = buf.data();
        const char* end = s + size;
        if (size >= 3 && (unsigned char)s[0] == 0xEF) s += 3;
        while (s < end) {
            if (std::strchr(" \t\r\n,;", *s) && *s) { ++s; continue; }
            char* stop = nullptr;
            double v = std::strtod(s, &stop);
            if (stop == s)
                throw std::runtime_error("non-numeric text at byte " +
                                         std::to_string(s - buf.data()) + " of " + p.input);
            g.push_back(v);
            s = stop;
        }
        if (g.size() == cells + 2 && g[0] == p.n && g[1] == p.n) g.erase(g.begin(), g.begin() + 2);
        if (g.size() != cells)
            throw std::runtime_error("expected " + std::to_string(cells) + " values, found " +
                                     std::to_string(g.size()) + " (check --n)");
    }
    for (double v : g)
        if (!std::isfinite(v)) throw std::runtime_error("input contains NaN or Inf");
    return g;
}

inline void save_map(const std::string& path, const std::vector<double>& g) {
    if (path.empty()) return;
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f || std::fwrite(g.data(), sizeof(double), g.size(), f) != g.size() || std::fclose(f) != 0)
        throw std::runtime_error("cannot write " + path);
}

// One machine-readable line used by scripts/bench.sh.
inline void print_result(const char* version, int procs, const Params& p, double total,
                         double compute, long long clean, const std::vector<double>& g) {
    double sum = 0, mx = 0;
    for (double v : g) { sum += v; mx = std::max(mx, v); }
    std::printf("RESULT version=%s procs=%d n=%d steps=%d total=%.4f compute=%.4f "
                "clean=%lld sum=%.17g max=%.17g\n",
                version, procs, p.n, p.steps, total, compute, clean, sum, mx);
}

inline double now() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
