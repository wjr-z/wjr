#include "detail.hpp"

#include <algorithm>
#include <random>
#include <vector>
#include <wjr/biginteger/detail/mul.hpp>

namespace {
using namespace wjr;

TEST(biginteger, toom3_child_boundaries) {
    std::mt19937_64 rng(911);
    for (bool square : {false, true}) {
        const size_t first = square ? WJR_TOOM2_SQR_THRESHOLD : WJR_TOOM22_MUL_THRESHOLD;
        const size_t next = square ? WJR_TOOM3_SQR_THRESHOLD : WJR_TOOM33_MUL_THRESHOLD;
        for (size_t threshold : {first, next}) {
            for (size_t l : {threshold - 1, threshold, threshold + 1}) {
                if (l < 5) {
                    continue;
                }
                for (size_t n = 3 * l - 2; n <= 3 * l; ++n) {
                    for (size_t m : {n, n - 1, (2 * n + 12) / 3}) {
                        if (square && m != n) {
                            continue;
                        }
                        SCOPED_TRACE(testing::Message() << n << " x " << m << " square=" << square);
                        std::vector<uint64_t> x(n), y(m), actual(n + m), expected(n + m);
                        // The caller still supplies only the two interpolation buffers.
                        std::vector<uint64_t> scratch(4 * l);
                        for (bool full : {false, true}) {
                            auto generate = [&]() { return full ? UINT64_MAX : rng(); };
                            std::generate(x.begin(), x.end(), generate);
                            std::generate(y.begin(), y.end(), generate);
                            basecase_mul_s(expected.data(), x.data(), n,
                                           square ? x.data() : y.data(), m);
                            if (square) {
                                toom3_sqr(actual.data(), x.data(), n, scratch.data());
                            } else {
                                toom33_mul_s(actual.data(), x.data(), n, y.data(), m,
                                             scratch.data());
                            }
                            ASSERT_EQ(actual, expected);
                        }
                    }
                }
            }
        }
    }
}
} // namespace
