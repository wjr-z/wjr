#define NOMINMAX
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <random>
#include <sched.h>
#include <vector>
#include <wjr/biginteger/detail/mul.hpp>
using U = uint64_t;
namespace wjr {
decltype(toom55_mul_s) trial_toom55_mul_s;
decltype(toom63_mul_s) trial_toom63_mul_s;
decltype(toom5_sqr) trial_toom5_sqr;
void evalA(U *, const U *, size_t, size_t, size_t, unsigned, U *);
decltype(evalA) evalB;
} // namespace wjr
using namespace wjr;
volatile U sink;
int main() {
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
    std::mt19937_64 rng(606);
    std::vector<U> x(5000), y(5000), s(50000), a(10000), b(10000), ref(10000);
    puts("k,l,e,r,round,A,B");
    for (int k : {3, 5, 6, 55, 63, 50})
        for (int l : {32, 64, 161, 200, 257, 400})
            for (int e : {0, 1})
                for (int r : {l, l / 2 + 1}) {
                    bool full = k >= 50;
                    if (full && (e || (k != 63 && l < 161) || (k == 50 && l < 200)))
                        continue;
                    int n = (k == 63 ? 6 : 5) * l, m = k == 63 ? 3 * l : n;
                    if (full && r != l) {
                        n -= 1;
                        m -= 2;
                        if (k == 50)
                            m = n;
                    }
                    const int z = full ? n + m : 2 * l + 3;
                    auto go = [&](int v, U *d) {
                        if (!full)
                            (v ? evalB : evalA)(d, x.data(), l, r, k, e, s.data());
                        else if (k == 50)
                            (v ? trial_toom5_sqr : toom5_sqr)(d, x.data(), n, s.data());
                        else if (k == 55)
                            (v ? trial_toom55_mul_s : toom55_mul_s)(d, x.data(), n, y.data(), m,
                                                                    s.data());
                        else
                            (v ? trial_toom63_mul_s : toom63_mul_s)(d, x.data(), n, y.data(), m,
                                                                    s.data());
                    };
                    for (int i = 0; i < 7; i++) {
                        for (auto *p : {&x, &y})
                            for (auto &c : *p)
                                c = i == 0   ? 0
                                    : i == 1 ? ~U(0)
                                    : i == 2 ? (rng() & 1 ? ~U(0) : 0)
                                             : rng();
                        a[z] = b[z] = 341;
                        std::fill(s.begin(), s.end(), 3);
                        go(0, a.data());
                        std::fill(s.begin(), s.end(), 7);
                        go(1, b.data());
                        if (!std::equal(a.begin(), a.begin() + z, b.begin()) || a[z] != 341 ||
                            b[z] != 341) {
                            fprintf(stderr, "bad %d %d %d %d %d\n", k, l, e, r, i);
                            return 2;
                        }
                        if (full) {
                            basecase_mul_s(ref.data(), x.data(), n, k == 50 ? x.data() : y.data(),
                                           m);
                            if (!std::equal(a.begin(), a.begin() + z, ref.begin()))
                                return 4;
                        }
                    }
                    int reps = full ? std::max(2, 2000000 / (n * m)) : 40000 / l;
                    for (int t = -2; t < 51; t++) {
                        double tm[2];
                        int ord = rng() & 1;
                        for (int i = 0; i < 2; i++) {
                            int v = ord ^ i;
                            auto start = std::chrono::steady_clock::now();
                            for (int j = 0; j < reps; j++)
                                go(v, a.data());
                            tm[v] = std::chrono::duration<double, std::nano>(
                                        std::chrono::steady_clock::now() - start)
                                        .count() /
                                    reps;
                            sink = a[0];
                        }
                        if (t >= 0)
                            printf("%d,%d,%d,%d,%d,%.4f,%.4f\n", k, l, e, r, t, tm[0], tm[1]);
                    }
                }
}
