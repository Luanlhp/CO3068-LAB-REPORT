// Lab 3 - Parallel Computing (CO3068): Shock wave blast simulation with Work Pool model
//
// Modes:
//   seq      : sequential, 100 time steps, each step scans the WHOLE grid   (baseline)
//   seqopt   : sequential, single pass, arrival step computed directly      (optimised baseline)
//   step     : work pool, per time step -> row-block tasks + barrier        (parallel V1)
//   tile     : work pool, tile tasks, each tile simulates all 100 steps     (parallel V2)
//   tileopt  : work pool, tile tasks, arrival step computed directly        (parallel V3)
//
// Usage: ./lab3 <mode> [threads] [block]
//   threads : number of worker threads (default = hardware_concurrency)
//   block   : rows per task for "step" (default 16) / tile edge for "tile", "tileopt" (default 64)

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <mutex>
#include <queue>
#include <string>
#include <thread>
#include <vector>

// ------------------------------------------------------------------ parameters
static constexpr int    N          = 4000;          // grid is N x N
static constexpr double CELL       = 10.0;          // metres per cell edge
static constexpr double SOUND      = 343.0;         // m/s (shock front speed approximation)
static constexpr int    STEPS      = 100;           // simulated seconds, dt = 1 s
static constexpr double YIELD_KT   = 5000.0;        // total yield (kt TNT)
static constexpr double W_KG       = YIELD_KT * 1.0e6;   // 1 kt TNT = 1e6 kg
static const double     CBRT_W     = std::cbrt(W_KG);    // W^(1/3)
static constexpr double CENTER     = N / 2.0;       // blast at the centre of the map (cell units)

static const double COEF[9] = {2.611369, -1.690128, 0.00805, 0.336743, -0.005162,
                               -0.080923, -0.004785, 0.007930, 0.000768};

// Peak overpressure (kPa) at distance R (m)  -- Hopkinson-Cranz + Kingery-Bulmash fit
static inline double overpressure(double R) {
    double Z = R / CBRT_W;                               // scaled distance
    double U = -0.21436 + 1.35034 * std::log10(Z);
    double s = 0.0;                                      // Horner: sum_{i=0..8} c_i U^i
    for (int i = 8; i >= 0; --i) s = s * U + COEF[i];
    return std::pow(10.0, s);
}

// squared distance (m^2) from the centre of cell (i,j) to the blast point
static inline double dist2(int i, int j) {
    double dx = (i + 0.5 - CENTER) * CELL;               // +0.5 : use the cell centre,
    double dy = (j + 0.5 - CENTER) * CELL;               // so R never equals 0
    return dx * dx + dy * dy;
}

static std::vector<double> grid;                         // N*N, row-major, initially 0

// ------------------------------------------------------------------ kernels
// One time step s over rows [r0,r1): shock front radius = SOUND * s
static void step_rows(int s, int r0, int r1) {
    const double r  = SOUND * s;
    const double r2 = r * r;
    for (int i = r0; i < r1; ++i) {
        double* row = &grid[(size_t)i * N];
        for (int j = 0; j < N; ++j) {
            if (row[j] == 0.0) {                         // not yet reached by the shock
                double d2 = dist2(i, j);
                if (d2 <= r2) row[j] = overpressure(std::sqrt(d2));
            }
        }
    }
}

// All time steps over one tile (simulation kept: for each step test the front)
static void tile_all_steps(int r0, int r1, int c0, int c1) {
    for (int s = 1; s <= STEPS; ++s) {
        const double r  = SOUND * s;
        const double r2 = r * r;
        for (int i = r0; i < r1; ++i) {
            double* row = &grid[(size_t)i * N];
            for (int j = c0; j < c1; ++j) {
                if (row[j] == 0.0) {
                    double d2 = dist2(i, j);
                    if (d2 <= r2) row[j] = overpressure(std::sqrt(d2));
                }
            }
        }
    }
}

// Direct form: arrival second = ceil(R / 343); cell is written iff arrival <= STEPS
static void tile_direct(int r0, int r1, int c0, int c1) {
    const double lim = SOUND * STEPS;
    const double lim2 = lim * lim;
    for (int i = r0; i < r1; ++i) {
        double* row = &grid[(size_t)i * N];
        for (int j = c0; j < c1; ++j) {
            double d2 = dist2(i, j);
            if (d2 <= lim2) row[j] = overpressure(std::sqrt(d2));
        }
    }
}

// ------------------------------------------------------------------ work pool
// Task queue protected by a mutex (+ condition variable so idle workers sleep
// instead of busy-waiting). wait_all() acts as a barrier; destructor = graceful shutdown.
class WorkPool {
    std::queue<std::function<void()>> q;
    std::mutex m;
    std::condition_variable cv_task, cv_done;
    std::vector<std::thread> workers;
    size_t pending = 0;                                  // submitted but not yet finished
    bool stop = false;

    void run() {
        for (;;) {
            std::function<void()> task;
            {
                std::unique_lock<std::mutex> lk(m);
                cv_task.wait(lk, [&] { return stop || !q.empty(); });
                if (stop && q.empty()) return;
                task = std::move(q.front());
                q.pop();
            }
            task();
            {
                std::lock_guard<std::mutex> lk(m);
                if (--pending == 0) cv_done.notify_all();
            }
        }
    }

public:
    explicit WorkPool(int n) {
        for (int i = 0; i < n; ++i) workers.emplace_back(&WorkPool::run, this);
    }
    void submit(std::function<void()> f) {
        {
            std::lock_guard<std::mutex> lk(m);
            q.push(std::move(f));
            ++pending;
        }
        cv_task.notify_one();
    }
    void wait_all() {
        std::unique_lock<std::mutex> lk(m);
        cv_done.wait(lk, [&] { return pending == 0; });
    }
    ~WorkPool() {
        {
            std::lock_guard<std::mutex> lk(m);
            stop = true;
        }
        cv_task.notify_all();
        for (auto& t : workers) t.join();
    }
};

// ------------------------------------------------------------------ drivers
static void run_seq() {
    for (int s = 1; s <= STEPS; ++s) step_rows(s, 0, N);
}

static void run_seqopt() { tile_direct(0, N, 0, N); }

static void run_step(int threads, int block) {
    WorkPool pool(threads);
    for (int s = 1; s <= STEPS; ++s) {
        for (int r = 0; r < N; r += block) {
            int r1 = std::min(N, r + block);
            pool.submit([=] { step_rows(s, r, r1); });
        }
        pool.wait_all();                                  // step s+1 starts after step s
    }
}

static void run_tile(int threads, int block, bool direct) {
    WorkPool pool(threads);
    for (int r = 0; r < N; r += block)
        for (int c = 0; c < N; c += block) {
            int r1 = std::min(N, r + block), c1 = std::min(N, c + block);
            if (direct) pool.submit([=] { tile_direct(r, r1, c, c1); });
            else        pool.submit([=] { tile_all_steps(r, r1, c, c1); });
        }
    pool.wait_all();
}

// ------------------------------------------------------------------ main
int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "Usage: %s <seq|seqopt|step|tile|tileopt> [threads] [block]\n", argv[0]);
        return 1;
    }
    std::string mode = argv[1];
    int hw = (int)std::thread::hardware_concurrency();
    int threads = (argc > 2) ? std::atoi(argv[2]) : (hw > 0 ? hw : 4);
    int block   = (argc > 3) ? std::atoi(argv[3]) : (mode == "step" ? 16 : 64);
    if (threads < 1) threads = 1;
    if (block < 1) block = 1;

    grid.assign((size_t)N * N, 0.0);
    // touch memory so that page faults are not counted inside the timed region
    auto t0 = std::chrono::steady_clock::now();

    if      (mode == "seq")     run_seq();
    else if (mode == "seqopt")  run_seqopt();
    else if (mode == "step")    run_step(threads, block);
    else if (mode == "tile")    run_tile(threads, block, false);
    else if (mode == "tileopt") run_tile(threads, block, true);
    else { std::fprintf(stderr, "unknown mode %s\n", mode.c_str()); return 1; }

    auto t1 = std::chrono::steady_clock::now();
    double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    // verification (outside the timed region)
    double sum = 0.0;
    size_t zeros = 0;
    for (double v : grid) { sum += v; if (v == 0.0) ++zeros; }
    std::printf("mode=%s threads=%d block=%d time_ms=%.1f checksum=%.6e zero_cells=%zu "
                "P[nearest]=%.4e P[edge]=%.4e P[corner]=%.4e\n",
                mode.c_str(), (mode == "seq" || mode == "seqopt") ? 1 : threads, block, ms, sum, zeros,
                grid[(size_t)(N / 2) * N + N / 2], grid[(size_t)(N / 2) * N + 0], grid[0]);
    return 0;
}
