#include "detail.hpp"

#include <algorithm>
#include <random>
#include <vector>
#include <wjr/biginteger/detail/mul.hpp>

namespace {

using namespace wjr;

TEST(biginteger, toom4_workspace) {
    std::mt19937_64 rng(4404);
    const auto check = [&](size_t n, size_t m, bool square) {
        SCOPED_TRACE(testing::Message() << n << " x " << m << " square=" << square);
        std::vector<uint64_t> x(n), y(m), actual(n + m), expected(n + m);
        std::generate(x.begin(), x.end(), [&] { return rng(); });
        std::generate(y.begin(), y.end(), [&] { return rng(); });
        basecase_mul_s(expected.data(), x.data(), n, square ? x.data() : y.data(), m);

        std::vector<uint64_t> scratch(6 * ((n + 3) / 4));
        if (square) {
            toom4_sqr(actual.data(), x.data(), n, scratch.data());
        } else {
            toom44_mul_s(actual.data(), x.data(), n, y.data(), m, scratch.data());
        }
        ASSERT_EQ(actual, expected);

        std::fill(actual.begin(), actual.end(), 0);
        if (square) {
            sqr(actual.data(), x.data(), n);
        } else if (n == m) {
            mul_n(actual.data(), x.data(), y.data(), n);
        } else {
            mul_s(actual.data(), x.data(), n, y.data(), m);
        }
        ASSERT_EQ(actual, expected);
    };

    for (size_t m = WJR_TOOM44_MUL_THRESHOLD; m < WJR_TOOM55_MUL_THRESHOLD; ++m) {
        check(m, m, false);
        // The longest admitted n maximizes the gap between the two split lengths.
        const size_t last = (4 * m - 21) / 3;
        if (last > m) {
            ASSERT_TRUE(toom44_ok(last, m));
            ASSERT_FALSE(toom44_ok(last + 1, m));
            check(last, m, false);
        }
    }
    for (size_t n = WJR_TOOM4_SQR_THRESHOLD; n < WJR_TOOM5_SQR_THRESHOLD; ++n) {
        check(n, n, true);
    }
}

} // namespace
