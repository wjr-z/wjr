#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

using U = uint64_t;
using Fn = void (*)(U *, const U *, size_t) noexcept;
namespace wjr {
void original(U *, const U *, size_t) noexcept;
void trial(U *, const U *, size_t) noexcept;
} // namespace wjr
static volatile U sink;
int main(int argc, char **argv) {
    int rounds = std::atoi(argv[1]);
    std::mt19937_64 rng(921);
    Fn f[] = {wjr::original, wjr::trial};
    std::vector<std::pair<int, int>> shapes;
    for (int n = 1; n <= 65; ++n)
        shapes.emplace_back(n, n);
    for (int n : {96, 127, 128, 255, 256})
        shapes.emplace_back(n, n);
    std::shuffle(shapes.begin(), shapes.end(), rng);
    puts("n,m,round,A,B");
    for (auto [n, m] : shapes) {
        std::vector<U> x(n), y(m), ref(n + m + 2), z(n + m + 2);
        for (int k = 0; k < 5 + n; k++) {
            for (auto &v : x)
                v = k == 0 ? 0 : k == 1 ? UINT64_MAX : rng();
            for (auto &v : y)
                v = k == 0 || k == 1 ? UINT64_MAX : rng();
            if (k >= 5) {
                std::fill(x.begin(), x.end(), UINT64_MAX);
                x[k - 5] = uint64_t(1) << 63;
                if (k == 5 && n >= 2) {
                    x[0] = 0xc000000000000000ULL;
                    x[n - 1] = 0xaaaaaaaaaaaaaaaaULL;
                }
            }
            std::fill(ref.begin(), ref.end(), 0);
            ref.front() = ref.back() = 941;
            for (int i = 0; i < m; i++) {
                U carry = 0;
                for (int j = 0; j < n; j++) {
                    __uint128_t t = __uint128_t(x[j]) * x[i] + ref[i + j + 1] + carry;
                    ref[i + j + 1] = U(t);
                    carry = U(t >> 64);
                }
                ref[i + n + 1] = carry;
            }
            for (auto fn : f) {
                std::fill(z.begin(), z.end(), 941);
                fn(z.data() + 1, x.data(), n);
                if (z != ref) {
                    fprintf(stderr, "failed %d x %d case %d\n", n, m, k);
                    return 2;
                }
            }
        }
        if (n <= 34 && !(n == m || m == 1 || m == 3 || m == 11))
            continue;
        for (auto &v : x)
            v = rng();
        int reps = std::clamp(180000 / (n * m), 4, 12000);
        for (int i = -2; i < rounds; i++) {
            double t[2];
            int order = rng() & 1;
            for (int j = 0; j < 2; j++) {
                int v = j ^ order;
                auto start = std::chrono::steady_clock::now();
                for (int r = 0; r < reps; r++)
                    f[v](z.data() + 1, x.data(), n);
                auto end = std::chrono::steady_clock::now();
                sink = z[1];
                t[v] = std::chrono::duration<double, std::nano>(end - start).count() / reps;
            }
            if (i >= 0)
                printf("%d,%d,%d,%.5f,%.5f\n", n, m, i, t[0], t[1]);
        }
    }
}
