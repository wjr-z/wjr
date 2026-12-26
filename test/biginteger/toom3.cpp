#include "detail.hpp"

#include <algorithm>
#include <random>
#include <vector>
#include <wjr/biginteger/detail/mul.hpp>

namespace {

using namespace wjr;

TEST(biginteger, balanced_toom3_workspace) {
    std::mt19937_64 rng(3303);
    for (bool square : {false, true}) {
        const size_t first = square ? WJR_TOOM3_SQR_THRESHOLD : WJR_TOOM33_MUL_THRESHOLD;
        const size_t last = square ? WJR_TOOM4_SQR_THRESHOLD : WJR_TOOM44_MUL_THRESHOLD;
        for (size_t n = first; n < last; ++n) {
            SCOPED_TRACE(testing::Message() << n << " square=" << square);
            std::vector<uint64_t> x(n), y(n), actual(2 * n), expected(2 * n);
            std::generate(x.begin(), x.end(), [&] { return rng(); });
            std::generate(y.begin(), y.end(), [&] { return rng(); });
            basecase_mul_s(expected.data(), x.data(), n, square ? x.data() : y.data(), n);

            // Exercise the exact scratch boundary independently of the arena's padding.
            std::vector<uint64_t> scratch(4 * ((n + 2) / 3));
            if (square) {
                toom3_sqr(actual.data(), x.data(), n, scratch.data());
            } else {
                toom33_mul_s(actual.data(), x.data(), n, y.data(), n, scratch.data());
            }
            ASSERT_EQ(actual, expected);

            std::fill(actual.begin(), actual.end(), 0);
            if (square) {
                sqr(actual.data(), x.data(), n);
            } else {
                mul_n(actual.data(), x.data(), y.data(), n);
            }
            ASSERT_EQ(actual, expected);
        }
    }
}

} // namespace
