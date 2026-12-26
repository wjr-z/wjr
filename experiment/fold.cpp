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
extern "C" F orig, fold;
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
    for (int m = 5; m <= 152; ++m)
        for (int n = m + 2; n + 8 <= 3 * m; ++n) {
            int l = std::max((n + 2) / 3, (m + 1) / 2);
            if (n <= 2 * l || m <= l || n + m < 4 * l)
                continue;
            std::vector<U> a(n), b(m), d(n + m + 2, 17), ref = d;
            for (int t = 0; t < 8; ++t) {
                for (auto &x : a)
                    x = t == 0 ? 0 : t == 1 ? ~U(0) : rng();
                for (auto &x : b)
                    x = t == 0 ? ~U(0) : t == 1 ? ~U(0) : rng();
                if (t == 2 || t == 3)
                    std::fill(a.begin() + (t == 2 ? 0 : 2 * l), a.begin() + (t == 2 ? l : n), 0);
                if (t == 4)
                    std::copy(b.begin() + l, b.end(), b.begin());
                if (t == 5)
                    std::fill(a.begin() + l, a.begin() + 2 * l, 0);
                wjr::basecase_mul_s(ref.data() + 1, a.data(), n, b.data(), m);
                fold(d.data() + 1, a.data(), n, b.data(), m, 3);
                if (d != ref) {
                    fprintf(stderr, "error direct %d %d %d\n", n, m, t);
                    return 6;
                }
            }
        }
    F *f[] = {orig, fold};
    puts("n,m,kind,t,orig,fold");
    for (auto [n, m] : std::vector<std::pair<int, int>>{
             {28, 22},    {29, 23},     {32, 22},   {32, 25},   {33, 22},   {33, 23},   {34, 22},
             {35, 23},    {36, 23},     {36, 25},   {38, 22},   {38, 25},   {39, 25},   {40, 23},
             {40, 32},    {43, 25},     {47, 32},   {48, 32},   {49, 32},   {52, 41},   {55, 32},
             {60, 41},    {60, 48},     {62, 41},   {63, 41},   {71, 41},   {71, 48},   {72, 48},
             {73, 48},    {79, 63},     {80, 64},   {83, 48},   {90, 72},   {93, 63},   {95, 63},
             {95, 64},    {96, 63},     {96, 64},   {97, 64},   {102, 81},  {104, 83},  {107, 72},
             {108, 72},   {109, 72},    {110, 63},  {111, 64},  {120, 81},  {122, 81},  {123, 81},
             {123, 83},   {125, 72},    {125, 83},  {126, 83},  {126, 84},  {127, 84},  {141, 81},
             {143, 95},   {144, 95},    {145, 83},  {146, 84},  {150, 100}, {151, 100}, {166, 95},
             {174, 100},  {191, 127},   {192, 127}, {210, 140}, {211, 140}, {222, 127}, {228, 152},
             {229, 152},  {244, 140},   {265, 152}, {144, 32},  {225, 50},  {288, 64},  {512, 128},
             {1024, 768}, {4096, 1024}, {27, 22},   {39, 22},   {230, 153}}) {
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
            auto x = aa.data() + i * n, y = bb.data() + i * m;
            wjr::basecase_mul_s(ref.data() + 1, x, n, y, m);
            for (auto fn : f) {
                std::fill(d.begin(), d.end(), 17);
                fn(d.data() + 1, x, n, y, m, mode);
                if (d != ref)
                    return 5;
            }
        }
        for (int rotating = 0; rotating < 2; ++rotating) {
            int reps = (std::max)(2, 4000000 / (n * m));
            for (int t = -3; t < 17; t++) {
                double tm[2];
                int order[] = {0, 1};
                std::shuffle(order, order + 2, rng);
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
                    printf("%d,%d,%d,%d,%.4f,%.4f\n", n, m, mode + 3 * rotating, t, tm[0], tm[1]);
            }
        }
    }
}
