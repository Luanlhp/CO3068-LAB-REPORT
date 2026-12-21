// Helpers shared by the MPI versions.
#pragma once
#include <mpi.h>
#include "common.hpp"

// Size and offset of part r when n items are split into `parts` nearly equal parts.
inline int part_size(int n, int parts, int r) { return n / parts + (r < n % parts ? 1 : 0); }
inline int part_begin(int n, int parts, int r) { return r * (n / parts) + std::min(r, n % parts); }

[[noreturn]] inline void die(const std::string& msg) {
    std::fprintf(stderr, "error: %s\n", msg.c_str());
    MPI_Abort(MPI_COMM_WORLD, 1);
    std::abort();
}

// Row-block (1-D) distribution of the global map with MPI_Scatterv / MPI_Gatherv.
struct Rows {
    int n, size, rank;
    std::vector<int> cnt, dsp;
    MPI_Datatype row_type;
    Rows(int n_, int size_, int rank_) : n(n_), size(size_), rank(rank_), cnt(size_), dsp(size_) {
        for (int r = 0; r < size; ++r) { cnt[r] = part_size(n, size, r); dsp[r] = part_begin(n, size, r); }
        MPI_Type_contiguous(n, MPI_DOUBLE, &row_type);
        MPI_Type_commit(&row_type);
    }
    ~Rows() { MPI_Type_free(&row_type); }
    int h() const { return cnt[rank]; }

    void scatter(const std::vector<double>& map, Block& b) const {
        std::vector<double> tmp((size_t)h() * n);
        MPI_Scatterv(map.data(), cnt.data(), dsp.data(), row_type,
                     tmp.data(), h(), row_type, 0, MPI_COMM_WORLD);
        for (int i = 0; i < h(); ++i) std::memcpy(b.row(i), &tmp[(size_t)i * n], n * sizeof(double));
    }
    void gather(Block& b, std::vector<double>& map) const {
        std::vector<double> tmp((size_t)h() * n);
        for (int i = 0; i < h(); ++i) std::memcpy(&tmp[(size_t)i * n], b.row(i), n * sizeof(double));
        MPI_Gatherv(tmp.data(), h(), row_type,
                    map.data(), cnt.data(), dsp.data(), row_type, 0, MPI_COMM_WORLD);
    }
};
