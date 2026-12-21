// Reads / writes the n x n heat map. Accepts text/CSV (separators: space, tab, newline, ',' ';',
// optionally preceded by "n n") or raw binary float64 / float32, row-major.
#pragma once
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

inline std::vector<double> synthetic_map(int n) {
    // Baseline 30 C everywhere, a hot peak at the centre that decays towards the surroundings.
    std::vector<double> g((size_t)n * n);
    const double c = (n - 1) / 2.0, sigma = n / 25.0;
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j) {
            double d2 = (i - c) * (i - c) + (j - c) * (j - c);
            g[(size_t)i * n + j] = 30.0 + 2000.0 * std::exp(-d2 / (2 * sigma * sigma));
        }
    return g;
}

inline std::vector<double> load_map(const std::string& path, int n) {
    if (path.empty()) return synthetic_map(n);
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) throw std::runtime_error("cannot open " + path);
    std::fseek(f, 0, SEEK_END);
    long size = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    std::vector<char> buf((size_t)size + 1, 0);
    size_t got = std::fread(buf.data(), 1, (size_t)size, f);
    std::fclose(f);
    if (got != (size_t)size) throw std::runtime_error("short read on " + path);

    const size_t cells = (size_t)n * n;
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
        g.resize(cells);
        if ((size_t)size == cells * sizeof(double)) {
            std::memcpy(g.data(), buf.data(), (size_t)size);
        } else if ((size_t)size == cells * sizeof(float)) {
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
            if (*s && std::strchr(" \t\r\n,;", *s)) { ++s; continue; }
            char* stop = nullptr;
            double v = std::strtod(s, &stop);
            if (stop == s)
                throw std::runtime_error("non-numeric text at byte " +
                                         std::to_string(s - buf.data()) + " of " + path);
            g.push_back(v);
            s = stop;
        }
        if (g.size() == cells + 2 && g[0] == n && g[1] == n) g.erase(g.begin(), g.begin() + 2);
        if (g.size() != cells)
            throw std::runtime_error("expected " + std::to_string(cells) + " values, found " +
                                     std::to_string(g.size()) + " (check --n)");
    }
    for (double v : g)
        if (!std::isfinite(v)) throw std::runtime_error("input contains NaN or Inf");
    return g;
}

inline void save_map(const std::string& path, const double* g, size_t cells) {
    if (path.empty()) return;
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f || std::fwrite(g, sizeof(double), cells, f) != cells || std::fclose(f) != 0)
        throw std::runtime_error("cannot write " + path);
}
