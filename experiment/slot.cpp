#include <wjr/memory/uninitialized.hpp>
struct Vec {
    double x, y;
};
#if TAG == 0
using V = Vec;
using U = Vec;
using D = double;
#else
using V = wjr::lazy_initialized<Vec>;
using D = wjr::lazy_initialized<double>;
using U = wjr::uninitialized<Vec>;
#endif
#define CAT2(a, b) a##b
#define CAT(a, b) CAT2(a, b)
#define FN(x) CAT(x, TAG)
static_assert(sizeof(V) == 16 && alignof(V) == 8);
constexpr int lifetime() {
    wjr::uninitialized<int> a;
    a.emplace(13);
    int i = *a;
    a.reset();
    a.emplace(7);
    i += *a;
    a.reset();
    return i;
}
static_assert(lifetime() == 20);
#ifdef CALLEE
    #if TAG == 0
double FN(sum)(V a) { return a.x + a.y; }
double FN(dbl)(D a) { return a + a; }
double FN(manual)(U a) { return a.x + a.y; }
    #else
double FN(sum)(V a) { return a->x + a->y; }
double FN(dbl)(D a) { return *a + *a; }
double FN(manual)(U a) { return a->x + a->y; }
    #endif
#else
double FN(sum)(V);
double FN(dbl)(D);
double FN(manual)(U);
extern "C" double FN(run)(int k, const Vec *x, int n) {
    double s = 0;
    switch (k) {
    #if TAG == 0
    case 0:
    case 1:
        for (int i = 0; i < n; i++)
            s += x[i].x + x[i].y;
        break;
    #else
    case 0:
        for (int i = 0; i < n; i++) {
            U a;
            a.emplace(x[i]);
            s += a->x + a->y;
            a.reset();
        }
        break;
    case 1:
        for (int i = 0; i < n; i++) {
            V a(x[i]);
            s += a->x + a->y;
        }
        break;
    #endif
    case 5:
        for (int i = 0; i < n; i++)
            s = FN(sum)(V(Vec{s, x[i].x}));
        break;
    case 6:
        for (int i = 0; i < n; i++)
            s = FN(manual)(U(Vec{s, x[i].x}));
        break;
    case 2:
        for (int i = 0; i < n; i++)
            s += FN(sum)(V(x[i]));
        break;
    case 3:
        for (int i = 0; i < n; i++)
            s += FN(dbl)(D(x[i].x));
        break;
    case 4:
        for (int i = 0; i < n; i++)
            s += FN(manual)(U(x[i]));
        break;
    }
    return s;
}
#endif
