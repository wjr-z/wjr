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
extern "C" F orig, scratch, output;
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
    F *f[] = {orig, scratch, output};
    puts("n,m,kind,t,orig,scratch,output");
    for (auto [n, m] : std::vector<std::pair<int, int>>{
             {84, 84},     {85, 85},    {86, 86},   {90, 90},   {95, 95},   {96, 96},
             {97, 97},     {108, 108},  {120, 120}, {126, 126}, {127, 127}, {128, 128},
             {144, 144},   {150, 150},  {167, 167}, {168, 168}, {169, 169}, {180, 180},
             {192, 192},   {205, 205},  {206, 206}, {207, 207}, {124, 0},   {125, 0},
             {126, 0},     {128, 0},    {144, 0},   {168, 0},   {189, 0},   {192, 0},
             {207, 0},     {222, 0},    {240, 0},   {255, 0},   {256, 0},   {257, 0},
             {285, 0},     {286, 0},    {287, 0},   {85, 84},   {94, 84},   {97, 84},
             {91, 90},     {101, 90},   {104, 90},  {97, 96},   {108, 96},  {111, 96},
             {109, 108},   {121, 108},  {125, 108}, {121, 120}, {135, 120}, {139, 120},
             {151, 150},   {168, 150},  {174, 150}, {181, 180}, {202, 180}, {209, 180},
             {201, 200},   {225, 200},  {233, 200}, {39, 22},   {41, 23},   {42, 24},
             {43, 22},     {44, 22},    {45, 22},   {45, 23},   {46, 23},   {47, 23},
             {47, 24},     {48, 24},    {49, 22},   {49, 24},   {51, 23},   {54, 22},
             {54, 24},     {55, 31},    {56, 32},   {57, 23},   {58, 33},   {59, 24},
             {61, 31},     {62, 31},    {63, 31},   {63, 32},   {64, 32},   {65, 32},
             {65, 33},     {66, 33},    {67, 33},   {69, 31},   {70, 40},   {72, 32},
             {74, 33},     {76, 43},    {77, 31},   {79, 32},   {79, 40},   {80, 40},
             {81, 40},     {82, 33},    {84, 48},   {85, 43},   {86, 43},   {87, 43},
             {90, 40},     {95, 48},    {96, 43},   {96, 48},   {97, 48},   {99, 40},
             {107, 43},    {108, 48},   {111, 63},  {112, 64},  {119, 48},  {125, 63},
             {126, 63},    {126, 72},   {127, 63},  {127, 64},  {128, 64},  {129, 64},
             {141, 63},    {142, 81},   {143, 72},  {144, 64},  {144, 72},  {145, 72},
             {146, 83},    {147, 84},   {157, 63},  {159, 64},  {161, 81},  {162, 72},
             {162, 81},    {163, 81},   {165, 83},  {166, 83},  {167, 83},  {167, 84},
             {167, 95},    {168, 84},   {169, 84},  {179, 72},  {182, 81},  {182, 104},
             {186, 83},    {189, 84},   {189, 95},  {190, 95},  {191, 95},  {202, 81},
             {207, 83},    {207, 104},  {208, 104}, {209, 84},  {209, 104}, {210, 120},
             {213, 95},    {234, 104},  {237, 95},  {237, 135}, {238, 136}, {239, 120},
             {240, 120},   {241, 120},  {259, 104}, {269, 135}, {270, 120}, {270, 135},
             {271, 135},   {271, 136},  {272, 136}, {273, 136}, {273, 137}, {274, 137},
             {275, 137},   {289, 145},  {290, 145}, {291, 145}, {299, 120}, {303, 135},
             {303, 152},   {304, 152},  {305, 152}, {306, 136}, {308, 137}, {326, 145},
             {337, 135},   {339, 136},  {342, 137}, {342, 152}, {362, 145}, {379, 152},
             {128, 32},    {192, 32},   {513, 83},  {504, 84},  {960, 120}, {1216, 152},
             {83, 83},     {208, 208},  {123, 0},   {288, 0},   {512, 512}, {1024, 1024},
             {2048, 2048}, {4096, 4096}}) {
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
            int reps = (std::max)(2, 1500000 / (n * m));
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
