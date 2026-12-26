#include "detail.hpp"

#include <algorithm>
#include <random>
#include <vector>
#include <wjr/biginteger/detail/mul.hpp>

namespace {

using namespace wjr;

TEST(biginteger, toom5_workspace) {
    std::mt19937_64 rng(5505);
    const auto check = [&](size_t n, size_t m, bool square) {
        SCOPED_TRACE(testing::Message() << n << " x " << m << " square=" << square);
        std::vector<uint64_t> x(n), y(m), actual(n + m), expected(n + m);
        std::generate(x.begin(), x.end(), [&] { return rng(); });
        std::generate(y.begin(), y.end(), [&] { return rng(); });
        basecase_mul_s(expected.data(), x.data(), n, square ? x.data() : y.data(), m);

        std::vector<uint64_t> scratch(10 * ((n + 4) / 5));
        if (square) {
            toom5_sqr(actual.data(), x.data(), n, scratch.data());
        } else {
            toom55_mul_s(actual.data(), x.data(), n, y.data(), m, scratch.data());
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

    // Exercise all split residues, including the largest admitted aspect ratio.
    for (size_t m = WJR_TOOM55_MUL_THRESHOLD; m < WJR_TOOM55_MUL_THRESHOLD + 5; ++m) {
        check(m, m, false);
        const size_t last = (5 * m - 36) / 4;
        ASSERT_TRUE(toom55_ok(last, m));
        ASSERT_FALSE(toom55_ok(last + 1, m));
        check(last, m, false);
    }
    for (size_t n = WJR_TOOM5_SQR_THRESHOLD; n < WJR_TOOM5_SQR_THRESHOLD + 5; ++n) {
        check(n, n, true);
    }

    // A full-size child also dispatches to Toom-5.
    check(5 * WJR_TOOM55_MUL_THRESHOLD, 5 * WJR_TOOM55_MUL_THRESHOLD, false);
}

} // namespace
