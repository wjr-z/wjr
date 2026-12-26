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
decltype(_sqr_impl) trial_sqr_impl;
decltype(_mul_n_impl) trial_mul_n_impl;
} // namespace wjr
using namespace wjr;
extern "C" long long trial_abs(U *, const U *, const U *, size_t);
extern "C" long long old_abs(U *, const U *, const U *, size_t);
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
    for (int n = 1; n <= 128; n++) {
        for (int idx = 0; idx <= n; idx++)
            for (int sign : {0, 1}) {
                std::vector<U> a(n + 2, 456), b = a, ref(n + 2, 456), out = ref;
                for (int j = 1; j <= n; j++) {
                    a[j] = rng();
                    b[j] = j <= idx ? rng() : a[j];
                }
                if (idx) {
                    a[idx] = sign ? 0 : 1;
                    b[idx] = sign ? 1 : 0;
                }
                U borrow = 0;
                for (int j = 1; j <= n; j++) {
                    U x = sign ? b[j] : a[j], y = sign ? a[j] : b[j];
                    ref[j] = x - y - borrow;
                    borrow = (x < y) || (x == y && borrow);
                }
                for (int alias = 0; alias < 3; alias++) {
                    auto x = a, y = b;
                    auto &d = alias == 1 ? x : alias == 2 ? y : out;
                    if (trial_abs(d.data() + 1, x.data() + 1, y.data() + 1, n) !=
                            (idx ? (sign ? -1 : 1) : 0) ||
                        d != ref)
                        return 4;
                }
            }
    }
    puts("n,op,kind,i,A,B");
    std::vector<std::array<int, 3>> cases;
    for (int op = 0; op < 3; op++)
        for (int n = op == 0 ? 1 : op == 1 ? 22 : 34; n <= (op == 0 ? 64 : op == 1 ? 83 : 123); n++)
            for (int k = 0; k < 4; k++)
                cases.push_back({n, op, k});
    std::shuffle(cases.begin(), cases.end(), rng);
    for (auto [n, op, k] : cases) {
        int l = (n + 1) / 2, r = n - l;
        std::vector<U> pool(2 * n * 256), out(2 * n + 2, 123), ref(out);
        auto go = [&](int v, int j) {
            auto x = pool.data() + 2 * n * j, y = x + n, d = out.data() + 1;
            if (op == 0) {
                d[n] = (v ? trial_abs : old_abs)(d, x, y, n);
            }
            if (op == 1)
                (v ? trial_mul_n_impl : _mul_n_impl)(d, x, y, n);
            if (op == 2)
                (v ? trial_sqr_impl : _sqr_impl)(d, x, n);
        };
        for (int i = 0; i < 256; i++) {
            auto x = pool.data() + 2 * n * i, y = x + n;
            for (int j = 0; j < 2 * n; j++)
                x[j] = rng();
            if (op == 0) {
                if (k == 1)
                    x[n - 1] = ~U(0);
                if (k == 2)
                    x[n - 1] = 0;
                if (k == 3)
                    std::copy_n(y + n / 2, n - n / 2, x + n / 2);
            } else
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
            if (i < 6) {
                if (op)
                    basecase_mul_s(ref.data() + 1, x, n, op == 2 ? x : y, n);
                else {
                    go(0, i);
                    ref = out;
                }
                for (int v = 0; v < 2; v++) {
                    std::fill_n(out.data() + 1, op ? 2 * n : n + 1, 123);
                    go(v, i);
                    if (ref != out) {
                        auto o = ref;
                        std::fill_n(o.data() + 1, 2 * n, 0);
                        for (int a = 0; a < n; a++) {
                            U carry = 0;
                            for (int b = 0; b < n; b++) {
                                __uint128_t tmp =
                                    __uint128_t(x[a]) * (op == 2 ? x : y)[b] + o[a + b + 1] + carry;
                                o[a + b + 1] = U(tmp);
                                carry = U(tmp >> 64);
                            }
                            o[a + n + 1] = carry;
                        }
                        fprintf(stderr, "bad %d %d %d %d i=%d refok=%d outok=%d at=%td\n", n, op, k,
                                v, i, o == ref, o == out,
                                std::mismatch(ref.begin(), ref.end(), out.begin()).first -
                                    ref.begin());
                        for (int a = 0; a < 2 * n; a++)
                            fprintf(stderr, "%llx ", (unsigned long long)x[a]);
                        fprintf(stderr, "\n");
                        go(1, i);
                        fprintf(stderr, "trialok=%d\n", o == out);
                        return 2;
                    }
                }
            }
        }
        int reps = op ? std::max(40, 150000 / (n * n)) : 4096;
        std::vector<unsigned char> schedule(reps);
        for (int t = -2; t < rounds; t++) {
            for (auto &a : schedule)
                a = rng();
            double time[2];
            int order = rng() & 1;
            for (int i = 0; i < 2; i++) {
                int v = order ^ i;
                auto start = std::chrono::steady_clock::now();
                for (int j = 0; j < reps; j++)
                    go(v, schedule[j]);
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
