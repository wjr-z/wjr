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
             {128, 128},   {207, 207},   {208, 208},   {209, 209},   {256, 256},   {512, 512},
             {799, 799},   {800, 800},   {803, 803},   {1024, 1024}, {1040, 1040}, {2048, 2048},
             {4096, 4096}, {4799, 4799}, {512, 384},   {513, 257},   {1024, 512},  {1024, 768},
             {2048, 1024}, {4096, 1024}, {4096, 2048}, {4096, 3072}, {8192, 1024}, {10000, 1000},
             {288, 0},     {512, 0},     {980, 0},     {1040, 0},    {2048, 0}}) {
        int mode = m == 0 ? 2 : n == m ? 0 : 1;
        if (!m)
            m = n;
        std::vector<U> a(n), b(m), d(n + m + 2), ref(n + m + 2);
        for (int pattern = 0; pattern < 4; pattern++) {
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
        int reps = (std::max)(2, 10000000 / (n * m));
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
