#include <algorithm>
#include <chrono>
#include <cstdio>
#include <immintrin.h>
#include <random>
#include <vector>
#include <wjr/math/add.hpp>
#include <wjr/math/sub.hpp>
#ifdef _WIN32
    #include <windows.h>
#else
    #include <sched.h>
#endif
using U = uint64_t;
template <bool sub, int impl>
WJR_INTRINSIC_CONSTEXPR U op(U a, U b, U ci, U &co) {
    if (std::is_constant_evaluated() || impl == 1) {
        if constexpr (sub)
            return wjr::math::fallback_subc(a, b, ci, co);
        else
            return wjr::math::fallback_addc(a, b, ci, co);
    }
    if constexpr (impl == 0) {
        if constexpr (sub)
            return wjr::subc(a, b, ci, co);
        else
            return wjr::addc(a, b, ci, co);
    }
    unsigned long long v = 0;
    if constexpr (sub)
        co = _subborrow_u64((unsigned char)ci, a, b, &v);
    else
        co = _addcarry_u64((unsigned char)ci, a, b, &v);
    return v;
}
static_assert([] {
    U c = 0;
    return op<true, 2>(0, 1, 0, c) == UINT64_MAX && c == 1 &&
           op<false, 2>(UINT64_MAX, 0, c, c) == 0 && c == 1;
}());
#define PROBE(S, M, P)                                                                             \
    extern "C" WJR_NOINLINE U P##constant() {                                                      \
        U cf;                                                                                      \
        return op<S, M>(42, 12, 1, cf) + cf;                                                       \
    }                                                                                              \
    extern "C" WJR_NOINLINE U P##no_op(U a) {                                                      \
        U cf;                                                                                      \
        return op<S, M>(a, 0, 0, cf) + cf;                                                         \
    }                                                                                              \
    extern "C" WJR_NOINLINE U P##flag(U a, U b) {                                                  \
        U cf;                                                                                      \
        op<S, M>(a, b, 0, cf);                                                                     \
        return cf;                                                                                 \
    }                                                                                              \
    extern "C" WJR_NOINLINE U P##value(U a, U b, U c) {                                            \
        U cf;                                                                                      \
        return op<S, M>(a, b, c & 1, cf);                                                          \
    }                                                                                              \
    extern "C" WJR_NOINLINE U P##fold(U a, U b, U c) {                                             \
        U cf;                                                                                      \
        auto x = op<S, M>(a, b, 0, cf);                                                            \
        if constexpr (S)                                                                           \
            return x - c - cf;                                                                     \
        else                                                                                       \
            return x + c + cf;                                                                     \
    }                                                                                              \
    extern "C" WJR_NOINLINE U P##two(U a, U b, U c) {                                              \
        U cf;                                                                                      \
        auto x = op<S, M>(a, b, 0, cf);                                                            \
        return op<S, M>(x, c, cf, cf);                                                             \
    }
PROBE(true, 0, ws_)
PROBE(true, 1, fs_)
PROBE(true, 2, is_)
PROBE(false, 0, wa_)
PROBE(false, 1, fa_)
PROBE(false, 2, ia_)
using F = U(U *, const U *, const U *, size_t);
template <bool S, int M, int K>
WJR_NOINLINE U kernel(U *d, const U *x, const U *y, size_t n) {
    U c = 0, state = 0;
    for (size_t i = 0; i < n; ++i) {
        if constexpr (K == 0)
            d[i] = op<S, M>(x[i], y[i], 0, c);
        if constexpr (K == 1)
            d[i] = op < S, M == 3 ? 0 : M > (x[i], y[i], c, c);
        if constexpr (K == 2) {
            U z = op<S, M>(state, x[i], 0, c);
            d[i] = z;
            state = S ? z - y[i] - c : z + y[i] + c;
        }
        if constexpr (K == 3) {
            U z = op<S, M>(state, x[i], 0, c);
            d[i] = z;
            state = op < S, M == 3 ? 0 : M > (z, y[i], c, c);
        }
    }
    return K == 0 ? 0 : K == 1 ? c : state;
}
volatile U sink;
template <bool S, int K>
void test(std::mt19937_64 &r) {
    F *f[] = {kernel<S, 0, K>, kernel<S, 1, K>, kernel<S, 2, K>, kernel<S, 3, K>};
    for (size_t n : {16, 256, 4096}) {
        std::vector<U> x(n), y(n), d(n), ref(n);
        for (int t = 0; t < 24; t++) {
            U cf = 0, st = 0;
            for (size_t i = 0; i < n; i++) {
                x[i] = t == 0 ? 0 : t == 1 ? UINT64_MAX : r();
                y[i] = t < 2 ? UINT64_MAX : r();
                auto a = K >= 2 ? st : x[i], b = K >= 2 ? x[i] : y[i], cin = K == 1 ? cf : 0;
                ref[i] = S ? a - b - cin : a + b + cin;
                cf = S ? (a < b || (a == b && cin))
                       : (a > UINT64_MAX - b || (a == UINT64_MAX - b && cin));
                if (K >= 2)
                    st = S ? ref[i] - y[i] - cf : ref[i] + y[i] + cf;
            }
            for (auto fn : f)
                if (fn(d.data(), x.data(), y.data(), n) != (K == 0   ? 0
                                                            : K == 1 ? cf
                                                                     : st) ||
                    d != ref)
                    std::abort();
        }
        for (int t = -2; t < 15; t++) {
            int order[] = {0, 1, 2, 3};
            std::shuffle(order, order + 4, r);
            double tm[4];
            for (int j : order) {
                auto fn = f[j];
                auto start = std::chrono::steady_clock::now();
                U v = 0;
                for (size_t k = 0; k < 131072 / n; k++)
                    v += fn(d.data(), x.data(), y.data(), n);
                tm[j] = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() -
                                                                 start)
                            .count() /
                        131072;
                sink = v + d[0];
            }
            if (t >= 0)
                printf("%d,%d,%u,%d,%.6f,%.6f,%.6f,%.6f\n", S, K, unsigned(n), t, tm[0], tm[1],
                       tm[2], tm[3]);
        }
    }
}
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
    std::mt19937_64 r(45);
    puts("sub,case,n,t,wjr,fallback,intrinsic,first");
    test<true, 0>(r);
    test<true, 1>(r);
    test<true, 2>(r);
    test<true, 3>(r);
    test<false, 0>(r);
    test<false, 1>(r);
    test<false, 2>(r);
    test<false, 3>(r);
}
