#ifdef _WIN32
    #define NOMINMAX
    #include <windows.h>
#else
    #include <sched.h>
#endif
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <random>
#include <vector>
#include <wjr/biginteger/detail/mul.hpp>
using U = uint64_t;
#include <wjr/biginteger/detail/sub.hpp>
namespace wjr {
decltype(toom2_sqr) trialtoom2_sqr;
decltype(toom22_mul_s) trialtoom22_mul_s;
decltype(_sqr_impl) trial_sqr_impl;
decltype(_mul_n_impl) trial_mul_n_impl;
} // namespace wjr
using namespace wjr;
volatile U sink;
int main(int argc, char **argv) {
#ifdef _WIN32
    if (!SetThreadAffinityMask(GetCurrentThread(), 256))
        return 3;
#else
    cpu_set_t mask;
    if (sched_getaffinity(0, sizeof(mask), &mask))
        return 3;
    int cpu = 0;
    while (!CPU_ISSET(cpu, &mask))
        ++cpu;
    CPU_ZERO(&mask);
    CPU_SET(cpu, &mask);
    if (sched_setaffinity(0, sizeof(mask), &mask))
        return 3;
#endif
    std::mt19937_64 rng(703);
    int rounds = argc > 1 ? std::atoi(argv[1]) : 31;
    int bad = 0;
    for (int n = 4; n <= 123; n++) {
        int l = (n + 1) / 2, r = n - l;
        for (int k = 0; k < 5; k++) {
            std::vector<U> x(n), y(n), ref(2 * n), out(2 * n), stk(8 * n);
            std::fill_n(x.begin(), l, ~U(0));
            x[0]--;
            if (k == 1) {
                x[l] = 1;
            }
            if (k == 2) {
                x.assign(n, ~U(0));
            }
            if (k == 3 || k == 4) {
                x.assign(n, 0);
                int h = (l + 1) / 2;
                if (h >= r)
                    continue;
                x[n - 1] = x[r - 1] = 1;
                std::fill_n(x.begin(), h, ~U(0));
                x[0]--;
                if (k == 4) {
                    x[n - 1] = x[r - 1] = ~U(0);
                }
            }
            y = x;
            basecase_mul_s(ref.data(), x.data(), n, y.data(), n);
            for (int sq : {0, 1})
                for (int v : {0, 1}) {
                    if (sq)
                        (v ? trialtoom2_sqr : toom2_sqr)(out.data(), x.data(), n, stk.data());
                    else
                        (v ? trialtoom22_mul_s : toom22_mul_s)(out.data(), x.data(), n, y.data(), n,
                                                               stk.data());
                    if (out != ref) {
                        if (v) {
                            fprintf(stderr, "trial bad n=%d k=%d sq=%d\n", n, k, sq);
                            return 4;
                        }
                        ++bad;
                        if (n == 34 || n == 88)
                            fprintf(stderr, "old bad n=%d k=%d sq=%d at=%td\n", n, k, sq,
                                    std::mismatch(out.begin(), out.end(), ref.begin()).first -
                                        out.begin());
                    }
                }
        }
    }
    fprintf(stderr, "baseline failures %d\n", bad);
    puts("n,op,kind,i,A,B");
    std::vector<std::array<int, 3>> cases;
    for (int op = 1; op < 3; op++)
        for (int n = op == 1 ? 22 : 34; n <= (op == 1 ? 83 : 123); n++)
            for (int k = 0; k < 4; k++)
                cases.push_back({n, op, k});
    std::shuffle(cases.begin(), cases.end(), rng);
    for (auto [n, op, k] : cases) {
        int l = (n + 1) / 2, r = n - l;
        std::vector<U> pool(2 * n * 256), out(2 * n + 2, 123), ref(out);
        auto go = [&](int v, int j) {
            auto x = pool.data() + 2 * n * j, y = x + n, d = out.data() + 1;

            if (op == 1)
                (v ? trial_mul_n_impl : _mul_n_impl)(d, x, y, n);
            if (op == 2)
                (v ? trial_sqr_impl : _sqr_impl)(d, x, n);
        };
        for (int i = 0; i < 256; i++) {
            auto x = pool.data() + 2 * n * i, y = x + n;
            for (int j = 0; j < 2 * n; j++)
                x[j] = rng();
            for (auto p : {x, y}) {
                if (k == 1)
                    p[l - 1] = ~U(0);
                if (k == 2) {
                    p[l - 1] = 0;
                    if (l > r)
                        p[l - 2] = 0;
                }
                if (k == 3) {
                    if (l != r)
                        p[l - 1] = 0;
                    std::copy_n(p + l + r / 2, r - r / 2, p + r / 2);
                }
            }
            if (i < 12) {
                basecase_mul_s(ref.data() + 1, x, n, op == 2 ? x : y, n);
                std::fill_n(out.data() + 1, 2 * n, 123);
                go(1, i);
                if (ref != out)
                    return 2;
            }
        }
        int reps = std::max(48, 180000 / (n * n));
        for (int t = -2; t < rounds; t++) {
            double time[2];
            int order = rng() & 1;
            for (int i = 0; i < 2; i++) {
                int v = order ^ i;
                auto start = std::chrono::steady_clock::now();
                for (int j = 0; j < reps; j++)
                    go(v, (j + t * 31) & 255);
                time[v] = std::chrono::duration<double, std::nano>(
                              std::chrono::steady_clock::now() - start)
                              .count() /
                          reps;
                sink = out[1];
            }
            if (t >= 0)
                printf("%d,%d,%d,%d,%.5f,%.5f\n", n, op, k, t, time[0], time[1]);
        }
    }
}
