#include <algorithm>
#include <chrono>
#include <cstdio>
#include <random>
#ifdef _WIN32
    #include <windows.h>
#else
    #include <sched.h>
#endif
struct Vec {
    double x, y;
};
using F = double(int, const Vec *, int);
extern "C" F run0, run1, run2;
volatile double sink;
int main() {
#ifdef _WIN32
    if (!SetThreadAffinityMask(GetCurrentThread(), 256))
        return 3;
#else
    cpu_set_t m;
    if (sched_getaffinity(0, sizeof(m), &m))
        return 3;
    int id = 0;
    while (!CPU_ISSET(id, &m))
        ++id;
    CPU_ZERO(&m);
    CPU_SET(id, &m);
    if (sched_setaffinity(0, sizeof(m), &m))
        return 3;
#endif
    F *f[] = {run0, run1, run2};
    Vec x[1024];
    std::mt19937 gen(37);
    for (auto &v : x)
        v = {double(gen() % 1024), double(gen() % 1024)};
    puts("case,batch,native,array,empty");
    for (int k = 0; k < 7; k++) {
        double ref = 0;
        for (auto v : x)
            ref += k >= 5 ? v.x : v.x + (k == 3 ? v.x : v.y);
        for (auto fn : f)
            if (fn(k, x, 1024) != ref)
                return 4;
        for (int t = -5; t < 51; t++) {
            int o[] = {0, 1, 2};
            std::shuffle(o, o + 3, gen);
            double ns[3];
            for (int i : o) {
                auto fn = f[i];
                auto start = std::chrono::steady_clock::now();
                for (int r = 0; r < 768; r++)
                    sink = fn(k, x, 1024);
                ns[i] = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() -
                                                                 start)
                            .count() /
                        (768 * 1024);
            }
            if (t >= 0)
                printf("%d,%d,%.8f,%.8f,%.8f\n", k, t, ns[0], ns[1], ns[2]);
        }
    }
}
