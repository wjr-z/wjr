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
DECL(alignq);
DECL(funnel);
DECL(edge);
DECL(peel);
DECL(snap);
DECL(prefix);
DECL(combo);
DECL(base);
DECL(scalar);
DECL(hybrid);
DECL(dual);
DECL(same);
DECL(split);
DECL(block);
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
    std::vector<int> lengths;
    for (int i = 1; i <= 132; ++i)
        lengths.push_back(i);
    for (int i = 251; i <= 276; ++i)
        lengths.push_back(i);
    for (int i :
         {511, 512, 513, 1023, 1024, 1025, 2049, 2050, 2051, 2052, 2064, 4095, 4096, 4097, 8192})
        lengths.push_back(i);
    for (int n : lengths)
        for (int mode = 0; mode < 4; mode++)
            for (int c = 0; c < (mode < 2 ? (n > 276 ? 3 : 64) : 1); c++) {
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
    printf("n,mode,gap,offset,round");
    for (int j = 0; j < count; j++)
        printf(",ns%d", j);
    puts("");

    alignas(4096) static std::array<U, 18000> buf{};
    std::vector<std::array<int, 4>> cases;
    for (int n : {6,   7,   8,   12,  16,  17,  24,   32,   48,   64,   128,  255, 256,
                  257, 258, 259, 260, 511, 512, 1024, 2048, 4095, 4096, 4097, 8192})
        for (int m = 0; m < 4; m++)
            for (int gap : {0, 1, 4, n + 8, n + 9})
                for (int off = 0; off < 4; off++)
                    cases.push_back({n, m, gap, off});
    std::shuffle(cases.begin(), cases.end(), rng);
    for (auto [n, m, gap, off] : cases) {
        std::vector<U> seed(n + gap + 8);
        for (auto &v : seed)
            v = rng();
        int a = off + (m % 2 ? gap : 0), b = off + (m % 2 ? 0 : gap);
        for (int j = 0; j < count; j++) {
            std::copy(seed.begin(), seed.end(), buf.begin());
            U fill = 73549;
            unsigned c = m >= 2 ? 1 : 23;
            auto ret = f[j][m](buf.data() + b, buf.data() + a, n, c, fill);
            bool right = m % 2;
            if (ret != (right ? seed[a] << (64 - c) : seed[a + n - 1] >> (64 - c)))
                return 6;
            for (int i = 0; i < n; i++) {
                U cur = seed[a + i],
                  adj = right ? (i + 1 < n ? seed[a + i + 1] : fill) : (i ? seed[a + i - 1] : fill);
                if (buf[b + i] !=
                    (right ? ((cur >> c) | (adj << (64 - c))) : ((cur << c) | (adj >> (64 - c)))))
                    return 7;
            }
        }
        int reps = std::clamp(150000 / n, 24, 4800);
        std::array<int, count> order{};
        for (int j = 0; j < count; j++)
            order[j] = j;

        if (!rounds)
            continue;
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
                printf("%d,%d,%d,%d,%d", n, m, gap, off, t);
                for (double v : tm)
                    printf(",%.6f", v);
                puts("");
                if (!rounds)
                    return 0;
            }
        }
    }

    if (!rounds)
        return 0;
    std::array<int, count> order2{};
    for (int i = 0; i < count; i++)
        order2[i] = i;
    struct Item {
        int n, a, b;
        unsigned shift;
    };
    for (int group = 0; group < 5; group++)
        for (int m = 0; m < 4; m++) {
            std::array<Item, 512> jobs{};
            for (auto &j : jobs) {
                const int ranges[][2] = {{7, 40}, {41, 256}, {257, 512}, {513, 2048}, {2049, 8192}};
                auto bounds = ranges[group];
                int n = bounds[0] + rng() % (bounds[1] - bounds[0] + 1);
                int gaps[] = {0, 1, 2, 3, 4, n + 8 + int(rng() % 4)};
                int g = gaps[rng() % 6], off = rng() % 4;
                j = {n, off + (m % 2 ? g : 0), off + (m % 2 ? 0 : g), unsigned(1 + rng() % 63)};
            }
            for (int t = -2; t < rounds; t++) {
                std::shuffle(jobs.begin(), jobs.end(), rng);
                std::shuffle(order2.begin(), order2.end(), rng);
                double tm[count];
                for (int v : order2) {
                    auto fn = f[v][m];
                    std::fill(buf.begin(), buf.end(), U(123456789));
                    U val = 0;
                    auto start = std::chrono::steady_clock::now();
                    for (int j = 0; j < (group < 3 ? 12 : 2); j++)
                        for (auto q : jobs)
                            val ^= fn(buf.data() + q.b, buf.data() + q.a, q.n, q.shift, ~U(0));
                    tm[v] = std::chrono::duration<double, std::nano>(
                                std::chrono::steady_clock::now() - start)
                                .count() /
                            jobs.size() / (group < 3 ? 12 : 2);
                    sink = val;
                }
                if (t >= 0) {
                    printf("%d,%d,-1,-1,%d", -group - 1, m, t);
                    for (auto x : tm)
                        printf(",%.6f", x);
                    puts("");
                }
            }
        }
}
