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
extern "C" F orig, hand, automatic;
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
    F *f[] = {orig, hand, automatic};
    puts("n,m,kind,t,orig,hand,automatic");
    for (auto [n, m] : std::vector<std::pair<int, int>>{
             {21, 21},   {22, 22},   {23, 23},     {24, 24},     {25, 25},     {30, 30},
             {31, 31},   {32, 32},   {33, 33},     {40, 40},     {42, 42},     {43, 43},
             {44, 44},   {45, 45},   {48, 48},     {60, 60},     {63, 63},     {64, 64},
             {65, 65},   {80, 80},   {83, 83},     {84, 84},     {128, 128},   {208, 208},
             {256, 256}, {512, 512}, {1024, 1024}, {2048, 2048}, {4096, 4096}, {32, 26},
             {47, 40},   {65, 56},   {80, 69},     {512, 256},   {1024, 768},  {4096, 1024},
             {33, 0},    {34, 0},    {35, 0},      {36, 0},      {40, 0},      {48, 0},
             {63, 0},    {64, 0},    {67, 0},      {68, 0},      {69, 0},      {72, 0},
             {96, 0},    {123, 0},   {124, 0},     {256, 0},     {512, 0},     {1024, 0},
             {2048, 0}}) {
        int mode = m == 0 ? 2 : n == m ? 0 : 1;
        if (!m)
            m = n;
        std::vector<U> a(n), b(m), d(n + m + 2), ref(n + m + 2);
        for (int pattern = 0; pattern < 8; pattern++) {
            for (auto &v : a)
                v = pattern == 0 ? ~U(0) : pattern == 1 ? 0 : rng();
            for (auto &v : b)
                v = pattern == 0 ? ~U(0) : pattern == 1 ? 0 : rng();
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
        int reps = (std::max)(2, 2300000 / (n * m));
        for (int t = -3; t < 17; t++) {
            double tm[3];
            int order[] = {0, 1, 2};
            std::shuffle(order, order + 3, rng);
            for (int j : order) {
                auto fn = f[j];
                auto start = std::chrono::steady_clock::now();
                for (int i = 0; i < reps; i++)
                    fn(d.data() + 1, a.data(), n, b.data(), m, mode);
                tm[j] = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() -
                                                                 start)
                            .count() /
                        reps;
                sink = d[n];
            }
            if (t >= 0)
                printf("%d,%d,%d,%d,%.4f,%.4f,%.4f\n", n, m, mode, t, tm[0], tm[1], tm[2]);
        }
    }
}
