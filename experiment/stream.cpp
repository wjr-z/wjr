#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <immintrin.h>
#include <random>
#include <vector>
#ifdef _WIN32
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <windows.h>
#else
    #include <sched.h>
#endif
using U = uint64_t;
using F = U(U *, const U *, size_t, unsigned, U);
extern "C" F baserd, ntrd;
volatile U sink;
int main() {
#ifdef _WIN32
    if (!SetThreadAffinityMask(GetCurrentThread(), 256))
        return 3;
#else
    cpu_set_t a, b;
    CPU_ZERO(&b);
    if (sched_getaffinity(0, sizeof(a), &a))
        return 3;
    for (int i = 0; i < CPU_SETSIZE; i++)
        if (CPU_ISSET(i, &a)) {
            CPU_SET(i, &b);
            break;
        }
    if (sched_setaffinity(0, sizeof(b), &b))
        return 3;
#endif
    constexpr size_t M = 1 << 20;
    auto p = (U *)_mm_malloc(320 * M, 4096);
    if (!p)
        return 2;
    std::mt19937_64 r(234);
    for (size_t i = 0; i < 320 * M / 8; ++i)
        p[i] = r();
    F *f[] = {baserd, ntrd};
    puts("kib,gap,work,round,base_ns,nt_ns");
    for (int k : {16, 32, 64, 256, 2048, 65536}) {
        // Only valid for this test: aligned destination, n-1 divisible by 16.
        size_t n = k * 128 + 1;
        for (size_t gap : {size_t(0), size_t(4), n + 7}) {
            for (auto fn : f) {
                std::vector<U> ref(p, p + gap + n + 1);
                auto ret = fn(p, p + gap, n, 19, 123);
                if (ret != (ref[gap] << 45))
                    return 4;
                for (size_t i = 0; i < n; i++)
                    if (p[i] !=
                        ((ref[gap + i] >> 19) | ((i + 1 < n ? ref[gap + i + 1] : 123) << 45)))
                        return 5;
                if (!std::equal(p + n, p + n + gap + 1, ref.begin() + n))
                    return 6;
            }
            // 0: repeat, 1: sweep 64 MiB in separate chunks, 2: repeat and consume.
            for (int work = 0; work < 3; ++work) {
                if (k == 65536 && work == 0)
                    continue;
                size_t stride = (n + gap + 15) & ~size_t(7);
                size_t reps = work == 1 ? std::max(size_t(1), 64 * M / 8 / n)
                                        : std::max(size_t(1), 4 * M / 8 / n);
                for (int t = -2; t < 13; t++) {
                    double tm[2];
                    int first = r() & 1;
                    for (int j : {first, 1 - first}) {
                        auto fn = f[j];
                        U sum = 0;
                        auto q = p + (work == 1 ? (j ^ (t & 1)) * 144 * M / 8 : 0);
                        auto start = std::chrono::steady_clock::now();
                        for (size_t i = 0; i < reps; ++i) {
                            auto d = q + (work == 1 ? stride * i : 0);
                            sum ^= fn(d, d + gap, n, 19, 123);
                            if (work == 2)
                                for (size_t l = 0; l < n; l++)
                                    sum += d[l];
                        }
                        _mm_mfence();
                        tm[j] = std::chrono::duration<double, std::nano>(
                                    std::chrono::steady_clock::now() - start)
                                    .count() /
                                reps;
                        sink = sum;
                    }
                    if (t >= 0)
                        printf("%d,%zu,%d,%d,%.3f,%.3f\n", k, gap, work, t, tm[0], tm[1]);
                }
            }
        }
    }
    _mm_free(p);
}
