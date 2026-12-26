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
extern "C" F orig, six, seven;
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
    F *f[] = {orig, six, seven};
    puts("n,m,kind,t,orig,six,seven");
    for (auto [n, m] : std::vector<std::pair<int, int>>{
             {208, 208},   {209, 209},   {210, 210},   {211, 211},   {212, 212},  {224, 224},
             {255, 255},   {256, 256},   {257, 257},   {300, 300},   {320, 320},  {360, 360},
             {384, 384},   {448, 448},   {511, 511},   {512, 512},   {513, 513},  {600, 600},
             {640, 640},   {700, 700},   {768, 768},   {799, 799},   {288, 0},    {289, 0},
             {290, 0},     {291, 0},     {292, 0},     {320, 0},     {384, 0},    {448, 0},
             {511, 0},     {512, 0},     {513, 0},     {640, 0},     {700, 0},    {768, 0},
             {900, 0},     {979, 0},     {98, 84},     {112, 84},    {113, 84},   {125, 84},
             {100, 85},    {113, 85},    {114, 85},    {127, 85},    {105, 90},   {120, 90},
             {121, 90},    {134, 90},    {112, 96},    {128, 96},    {129, 96},   {143, 96},
             {130, 111},   {148, 111},   {149, 111},   {166, 111},   {140, 120},  {160, 120},
             {161, 120},   {179, 120},   {149, 127},   {169, 127},   {170, 127},  {190, 127},
             {158, 135},   {180, 135},   {181, 135},   {202, 135},   {168, 144},  {192, 144},
             {193, 144},   {215, 144},   {178, 152},   {202, 152},   {203, 152},  {227, 152},
             {187, 160},   {213, 160},   {214, 160},   {239, 160},   {210, 180},  {240, 180},
             {241, 180},   {269, 180},   {234, 200},   {266, 200},   {267, 200},  {299, 200},
             {242, 207},   {276, 207},   {277, 207},   {310, 207},   {209, 208},  {270, 208},
             {271, 208},   {311, 208},   {221, 220},   {286, 220},   {287, 220},  {329, 220},
             {256, 255},   {333, 255},   {334, 255},   {382, 255},   {289, 288},  {377, 288},
             {378, 288},   {431, 288},   {321, 320},   {419, 320},   {420, 320},  {479, 320},
             {386, 385},   {506, 385},   {507, 385},   {577, 385},   {481, 480},  {633, 480},
             {634, 480},   {719, 480},   {513, 512},   {675, 512},   {676, 512},  {767, 512},
             {601, 600},   {793, 600},   {794, 600},   {899, 600},   {721, 720},  {953, 720},
             {954, 720},   {1079, 720},  {800, 799},   {1058, 799},  {1059, 799}, {1198, 799},
             {230, 153},   {255, 153},   {280, 153},   {240, 160},   {266, 160},  {293, 160},
             {288, 192},   {320, 192},   {351, 192},   {311, 207},   {345, 207},  {379, 207},
             {312, 208},   {346, 208},   {381, 208},   {383, 255},   {425, 255},  {467, 255},
             {450, 300},   {500, 300},   {549, 300},   {576, 384},   {640, 384},  {703, 384},
             {768, 512},   {853, 512},   {938, 512},   {960, 640},   {1066, 640}, {1173, 640},
             {1199, 799},  {1331, 799},  {1464, 799},  {207, 207},   {287, 0},    {800, 800},
             {1024, 1024}, {2048, 2048}, {4096, 4096}, {4096, 3072}, {8192, 4096}}) {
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
