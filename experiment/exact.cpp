#include <algorithm>
#include <chrono>
#include <cstdio>
#include <random>
#include <vector>
#include <wjr/biginteger/detail/div.hpp>
#ifdef _WIN32
    #include <windows.h>
#else
    #include <sched.h>
#endif
using U = uint64_t;
using F = void(U *, const U *, size_t, U);
using namespace wjr;
#if WJR_HAS_BUILTIN(ASM_DIVEXACT_DBM1C) != 1
    #error requires BMI2 inline asm baseline
#endif
template <U c>
WJR_NOINLINE void orig(U *d, const U *s, size_t n, U h) {
    divexact_byc(d, s, n, integral_constant<U, c>{}, h);
}
template <U c>
WJR_NOINLINE void fused(U *d, const U *s, size_t n, U h) {
    constexpr auto p = _divexact_init<c>();
    static_assert(p.mode == 3);
    if constexpr (p.cl) {
        (void)rshift_n(d, s, n, p.cl, h);
        s = d;
    }
    U a = 0, b = 0;
    WJR_UNROLL(4)
    for (size_t i = 0; i < n; ++i) {
        U hi, cf;
        const U x = subc(a, mul(s[i], UINT64_MAX / p.p0, hi), 0, cf);
        a = x - hi - cf;
        const U y = subc(b, mul(x, UINT64_MAX / p.p1, hi), 0, cf);
        b = y - hi - cf;
        d[i] = y;
    }
}

#if !defined(__x86_64__) || !defined(__BMI2__) || !WJR_HAS_FEATURE(GCC_STYLE_INLINE_ASM)
    #error This experiment requires the x86-64 BMI2 baseline and GNU inline assembly.
#endif
WJR_INTRINSIC_INLINE U step(U &state, U v, U bd) {
    U hi, mid;
    U lo = mul(v, bd, hi);
    asm("sub{q %[lo], %[s]| %[s], %[lo]}\n\t"
        "mov{q %[s], %[mid]| %[mid], %[s]}\n\t"
        "sbb{q %[hi], %[s]| %[s], %[hi]}"
        : [s] "+&r"(state), [mid] "=&r"(mid)
        : [lo] "r"(lo), [hi] "r"(hi)
        : "cc");
    return mid;
}
template <U c>
WJR_NOINLINE void paired(U *d, const U *s, size_t n, U h) {
    constexpr auto p = _divexact_init<c>();
    static_assert(p.mode == 3);
    if constexpr (p.cl) {
        (void)rshift_n(d, s, n, p.cl, h);
        s = d;
    }
    U a = 0, b = 0;
    WJR_UNROLL(4)
    for (size_t i = 0; i < n; ++i) {
        const U x = step(a, s[i], UINT64_MAX / p.p0);
        d[i] = step(b, x, UINT64_MAX / p.p1);
    }
}
template <U c>
WJR_NOINLINE void twice(U *d, const U *s, size_t n, U h) {
    constexpr auto p = _divexact_init<c>();
    static_assert(p.mode == 3);
    if constexpr (p.cl) {
        (void)rshift_n(d, s, n, p.cl, h);
        s = d;
    }
    U a = 0, b = 0;
    WJR_UNROLL(4)
    for (size_t i = 0; i < n; ++i) {
        U hi, cf;
        const U x = subc(a, mul(s[i], UINT64_MAX / p.p0, hi), 0, cf);
        a = subc(x, hi, cf, cf);
        const U y = subc(b, mul(x, UINT64_MAX / p.p1, hi), 0, cf);
        b = subc(y, hi, cf, cf);
        d[i] = y;
    }
}
template <U c>
WJR_NOINLINE void native_pair(U *d, const U *s, size_t n, U h) {
    constexpr auto p = _divexact_init<c>();
    static_assert(p.mode == 3);
    if constexpr (p.cl) {
        (void)rshift_n(d, s, n, p.cl, h);
        s = d;
    }
    U a = 0, b = 0;
    WJR_UNROLL(4)
    for (size_t i = 0; i < n; ++i) {
        U hi;
        unsigned long long x, y, next;
        auto cf = _subborrow_u64(0, a, mul(s[i], UINT64_MAX / p.p0, hi), &x);
        _subborrow_u64(cf, x, hi, &next);
        a = next;
        cf = _subborrow_u64(0, b, mul(U(x), UINT64_MAX / p.p1, hi), &y);
        _subborrow_u64(cf, y, hi, &next);
        b = next;
        d[i] = y;
    }
}
volatile U sink;
int main(int argc, char **) {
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
    std::mt19937_64 rng(305);
    puts("c,n,gap,t,orig,fused,twice,paired,native_pair");
    for (U c : {9, 45, 36}) {
        F *f[] = {c == 9    ? orig<9>
                  : c == 45 ? orig<45>
                            : orig<36>,
                  c == 9    ? fused<9>
                  : c == 45 ? fused<45>
                            : fused<36>,
                  c == 9    ? twice<9>
                  : c == 45 ? twice<45>
                            : twice<36>,
                  c == 9    ? paired<9>
                  : c == 45 ? paired<45>
                            : paired<36>,
                  c == 9    ? native_pair<9>
                  : c == 45 ? native_pair<45>
                            : native_pair<36>};
        for (int n : {1,  2,  3,  4,  5,   7,   8,   9,   15,  16,  17,  24,   31,   32,   33,
                      48, 64, 95, 96, 127, 128, 129, 192, 256, 384, 512, 1024, 2048, 4096, 8192}) {
            for (int gap : {0, 1, n + 8}) {
                std::vector<U> seed(n + gap + 1), buf(seed), q(n);
                U h = 0;
                for (int j = 0; j < 64; ++j) {
                    h = 0;
                    for (int i = 0; i < n; i++) {
                        q[i] = j == 0 ? 0 : j == 1 ? UINT64_MAX : rng();
                        auto v = (__uint128_t)q[i] * c + h;
                        seed[gap + i] = U(v);
                        h = U(v >> 64);
                    }
                    auto ref = seed;
                    std::copy(q.begin(), q.end(), ref.begin());
                    for (auto g : f) {
                        buf = seed;
                        g(buf.data(), buf.data() + gap, n, h);
                        if (buf != ref) {
                            printf("fail %llu %d %d\n", (unsigned long long)c, n, gap);
                            return 1;
                        }
                    }
                }
                if (argc > 1)
                    continue;
                int reps = (std::max)(4, 32768 / n);
                size_t stride = seed.size();
                std::vector<U> input(stride * reps);
                for (int i = 0; i < reps; i++)
                    std::copy(seed.begin(), seed.end(), input.begin() + i * stride);
                for (int t = -2; t < 15; t++) {
                    double tm[5];
                    int order[] = {0, 1, 2, 3, 4};
                    std::shuffle(order, order + 5, rng);
                    for (int j : order) {
                        auto fn = f[j];
                        buf = input;
                        auto st = std::chrono::steady_clock::now();
                        for (int i = 0; i < reps; ++i) {
                            auto d = buf.data() + i * stride;
                            fn(d, d + gap, n, h);
                        }
                        tm[j] = std::chrono::duration<double, std::nano>(
                                    std::chrono::steady_clock::now() - st)
                                    .count() /
                                reps;
                        sink = buf[n - 1];
                    }
                    if (t >= 0)
                        printf("%llu,%d,%d,%d,%.5f,%.5f,%.5f,%.5f,%.5f\n", (unsigned long long)c, n,
                               gap, t, tm[0], tm[1], tm[2], tm[3], tm[4]);
                }
            }
        }
    }
}
