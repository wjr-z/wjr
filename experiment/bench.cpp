#ifdef _WIN32
    #define NOMINMAX
    #include <windows.h>
#else
    #include <sched.h>
#endif
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>
using U = uint64_t;
using F = U(U *, const U *, size_t, unsigned, U);
#define DECL(x) extern "C" F x##ld, x##rd, x##lf, x##rf
DECL(edge);
DECL(peel);
DECL(snap);
DECL(prefix);
DECL(base);
DECL(windows);
DECL(both);
DECL(uniform);
#define ROW(x) {x##ld, x##rd, x##lf, x##rf}
F *f[][4] = {NAMES};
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
    std::mt19937_64 rng(804);
    constexpr int count = sizeof(f) / sizeof(f[0]);
    int rounds = std::atoi(argv[1]);
    for (int n = 1; n <= 132; n++)
        for (int mode = 0; mode < 4; mode++)
            for (int c = 0; c < (mode < 2 ? 64 : 1); c++) {
                const bool right = mode % 2;
                unsigned k = mode >= 2 ? 1 : c;
                U fill = rng();
                for (int gap : {0, 1, 2, 3, 4, 7, n / 2, n - 1, n, n + 3}) {
                    int a = (right ? gap : 0), b = (right ? 0 : gap);
                    std::vector<U> x(n + gap);
                    for (auto &v : x)
                        v = rng();
                    auto ref = x;
                    U carry = k ? (right ? x[a] << (64 - k) : x[a + n - 1] >> (64 - k)) : 0;
                    for (int i = 0; i < n; i++) {
                        U cur = x[a + i];
                        U adj =
                            right ? (i + 1 < n ? x[a + i + 1] : fill) : (i ? x[a + i - 1] : fill);
                        ref[b + i] = !k      ? cur
                                     : right ? ((cur >> k) | (adj << (64 - k)))
                                             : ((cur << k) | (adj >> (64 - k)));
                    }
                    for (int j = 0; j < count; j++) {
                        auto out = x;
                        if (f[j][mode](out.data() + b, out.data() + a, n, c, fill) != carry ||
                            out != ref) {
                            fprintf(stderr, "fail %d %d %d %d %d\n", j, n, mode, c, gap);
                            return 1;
                        }
                    }
                }
            }
    printf("n,mode,gap,round");
    for (int j = 0; j < count; j++)
        printf(",ns%d", j);
    puts("");
    if (!rounds)
        return 0;
    std::vector<std::array<int, 3>> cases;
    for (int n = 7; n <= 8192; n++) {
        if (n > 40 && n != 63 && n != 64 && n != 65 && n != 80 && n != 96 && n != 127 && n != 128 &&
            n != 129 && n != 192 && n != 256 && n != 512 && n != 1024 && n != 4096 && n != 8192)
            continue;
        for (int m = 0; m < 4; m++)
            for (int gap : {0, 1, n + 8})
                cases.push_back({n, m, gap});
    }
    std::shuffle(cases.begin(), cases.end(), rng);
    for (auto [n, m, gap] : cases) {
        std::vector<U> seed(n + gap + 8);
        for (auto &v : seed)
            v = rng();
        int a = 2 + (m % 2 ? gap : 0), b = 2 + (m % 2 ? 0 : gap);
        int reps = std::clamp(100000 / n, 24, 3500);
        std::array<int, count> order{};
        for (int j = 0; j < count; j++)
            order[j] = j;
        auto buf = seed;
        for (int t = -2; t < rounds; t++) {
            std::shuffle(order.begin(), order.end(), rng);
            double tm[count];
            U fill = rng();
            unsigned c = rng() % 63 + 1;
            for (int j : order) {
                std::copy(seed.begin(), seed.end(), buf.begin());
                auto fn = f[j][m];
                auto dst = buf.data() + b;
                auto src = buf.data() + a;
                auto start = std::chrono::steady_clock::now();
                U val = 0;
                for (int i = 0; i < reps; i++)
                    val ^= fn(dst, src, n, c, fill);
                tm[j] = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() -
                                                                 start)
                            .count() /
                        reps;
                sink = val ^ dst[0];
            }
            if (t >= 0) {
                printf("%d,%d,%d,%d", n, m, gap, t);
                for (double v : tm)
                    printf(",%.6f", v);
                puts("");
                if (!rounds)
                    return 0;
            }
        }
    }
}
