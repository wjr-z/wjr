#include <algorithm>
#include <chrono>
#include <cstdio>
#include <random>
#include <vector>
#include <wjr/biginteger/detail/mul.hpp>
#ifdef _WIN32
    #include <windows.h>
#else
    #include <sched.h>
#endif
using U = uint64_t;
using F = void(U *, const U *, size_t, const U *, size_t, int);
extern "C" F orig, direct, reuse;
volatile U sink;
int main() {
#ifdef _WIN32
    if (!SetThreadAffinityMask(GetCurrentThread(), 256))
        return 3;
#else
    cpu_set_t mask;
    if (sched_getaffinity(0, sizeof(mask), &mask))
        return 3;
    int id = 0;
    while (!CPU_ISSET(id, &mask))
        ++id;
    CPU_ZERO(&mask);
    CPU_SET(id, &mask);
    if (sched_setaffinity(0, sizeof(mask), &mask))
        return 3;
#endif
    std::mt19937_64 rng(37);
    F *f[] = {orig, direct, reuse};
    puts("n,m,kind,t,orig,direct,reuse");
    for (auto [n, m] : std::vector<std::pair<int, int>>{
             {800, 800},   {801, 801},   {802, 802},   {803, 803},   {804, 804},   {805, 805},
             {819, 819},   {839, 839},   {1023, 1023}, {1024, 1024}, {1040, 1040}, {1280, 1280},
             {1536, 1536}, {2048, 2048}, {3000, 3000}, {3999, 3999}, {4000, 4000}, {4096, 4096},
             {4799, 4799}, {980, 0},     {981, 0},     {982, 0},     {983, 0},     {984, 0},
             {1000, 0},    {1024, 0},    {1280, 0},    {1536, 0},    {2048, 0},    {3000, 0},
             {3199, 0},    {281, 153},   {305, 153},   {306, 153},   {307, 153},   {382, 153},
             {283, 154},   {307, 154},   {308, 154},   {309, 154},   {384, 154},   {285, 155},
             {309, 155},   {310, 155},   {311, 155},   {387, 155},   {296, 161},   {321, 161},
             {322, 161},   {323, 161},   {402, 161},   {351, 191},   {381, 191},   {382, 191},
             {383, 191},   {477, 191},   {382, 208},   {415, 208},   {416, 208},   {417, 208},
             {519, 208},   {468, 255},   {509, 255},   {510, 255},   {511, 255},   {637, 255},
             {470, 256},   {511, 256},   {512, 256},   {513, 256},   {639, 256},   {556, 303},
             {605, 303},   {606, 303},   {607, 303},   {757, 303},   {704, 384},   {767, 384},
             {768, 384},   {769, 384},   {959, 384},   {917, 500},   {999, 500},   {1000, 500},
             {1001, 500},  {1249, 500},  {1174, 640},  {1279, 640},  {1280, 640},  {1281, 640},
             {1599, 640},  {1465, 799},  {1597, 799},  {1598, 799},  {1599, 799},  {1997, 799},
             {1467, 800},  {1599, 800},  {1600, 800},  {1601, 800},  {1999, 800},  {1878, 1024},
             {2047, 1024}, {2048, 1024}, {2049, 1024}, {2559, 1024}, {2816, 1536}, {3071, 1536},
             {3072, 1536}, {3073, 1536}, {3839, 1536}, {900, 800},   {901, 801},   {956, 850},
             {1152, 1024}, {1440, 1280}, {2025, 1800}, {2304, 2048}, {3375, 3000}, {459, 153},
             {600, 200},   {765, 255},   {960, 320},   {1440, 480},  {918, 153},   {1200, 200},
             {1530, 255},  {1920, 320},  {2880, 480},  {1530, 153},  {2000, 200},  {2550, 255},
             {3200, 320},  {4800, 480},  {799, 799},   {979, 0},     {304, 152}}) {
        int mode = m == 0 ? 2 : n == m ? 0 : 1;
        if (!m)
            m = n;
        std::vector<U> a(n), b(m), d(n + m + 2), ref(n + m + 2);
        for (int pattern = 0; pattern < (n < 300 ? 40 : 8); pattern++) {
            for (auto &v : a)
                v = pattern == 0 ? ~U(0) : pattern == 1 ? 0 : rng();
            for (auto &v : b)
                v = pattern == 0 ? ~U(0) : pattern == 1 ? 0 : rng();
            if (pattern == 2 || pattern == 3) {
                a.back() = a[(n - 1) / 2];
                b.back() = b[(m - 1) / 2];
                if (pattern == 3) {
                    a.back() = 0;
                    b.back() = 0;
                }
            }
            auto y = mode == 2 ? a.data() : b.data();
            ref.front() = ref.back() = 17;
            wjr::basecase_mul_s(ref.data() + 1, a.data(), n, y, m);
            for (auto fn : f) {
                std::fill(d.begin(), d.end(), 17);
                fn(d.data() + 1, a.data(), n, y, m, mode);
                if (d != ref) {
                    fprintf(stderr, "wrong %d %d %d %d\n", n, m, mode, pattern);
                    return 1;
                }
            }
        }
        std::vector<U> aa(n * 64), bb(m * 64);
        for (auto &v : aa)
            v = rng();
        for (auto &v : bb)
            v = rng();
        for (int i = 0; i < 64; ++i) {
            auto x = aa.data() + i * n, y = mode == 2 ? x : bb.data() + i * m;
            wjr::basecase_mul_s(ref.data() + 1, x, n, y, m);
            for (auto fn : f) {
                std::fill(d.begin(), d.end(), 17);
                fn(d.data() + 1, x, n, y, m, mode);
                if (d != ref)
                    return 5;
            }
        }
        for (int rotating = 0; rotating < 2; ++rotating) {
            int reps = (std::max)(3, 4500000 / (n * m));
            for (int t = -3; t < 17; t++) {
                double tm[3];
                int order[] = {0, 1, 2};
                std::shuffle(order, order + 3, rng);
                for (int j : order) {
                    auto fn = f[j];
                    auto start = std::chrono::steady_clock::now();
                    for (int i = 0; i < reps; i++)
                        fn(d.data() + 1, aa.data() + (i & (rotating * 63)) * n, n,
                           bb.data() + (i & (rotating * 63)) * m, m, mode);
                    tm[j] = std::chrono::duration<double, std::nano>(
                                std::chrono::steady_clock::now() - start)
                                .count() /
                            reps;
                    sink = d[n];
                }
                if (t >= 0)
                    printf("%d,%d,%d,%d,%.4f,%.4f,%.4f\n", n, m, mode + 3 * rotating, t, tm[0],
                           tm[1], tm[2]);
            }
        }
    }
}
