#include "detail.hpp"

#include <algorithm>
#include <vector>
#include <wjr/biginteger/detail/mul.hpp>

namespace {

using namespace wjr;

TEST(biginteger, toom5_scratch_boundary) {
    std::mt19937_64 rng(3199);
    constexpr uint64_t guard = 0x45a93cf228fd10beULL;

    // Include every residue modulo five and both sides of the 16 KiB arena cutoff.
    for (size_t n : {800, 801, 802, 803, 804, 1020, 1021, 3199}) {
        const size_t l = (n + 4) / 5;
        std::vector<uint64_t> x(n), y(n), actual(2 * n), expected(2 * n);
        std::generate(x.begin(), x.end(), [&] { return rng(); });
        std::generate(y.begin(), y.end(), [&] { return rng(); });
        for (bool square : {false, true}) {
            SCOPED_TRACE(testing::Message() << n << " square=" << square);
            // Keep the former 2*rm overrun inside the test allocation.
            std::vector<uint64_t> scratch(12 * l, guard);
            if (square) {
                toom5_sqr(actual.data(), x.data(), n, scratch.data());
                basecase_sqr(expected.data(), x.data(), n);
            } else {
                toom55_mul_s(actual.data(), x.data(), n, y.data(), n, scratch.data());
                basecase_mul_s(expected.data(), x.data(), n, y.data(), n);
            }
            EXPECT_TRUE(std::all_of(scratch.begin() + 10 * l, scratch.end(),
                                    [=](uint64_t word) { return word == guard; }));
            ASSERT_EQ(actual, expected);
        }
    }
}

TEST(biginteger, karatsuba_balanced_scratch) {
    std::mt19937_64 rng(22034);
    for (bool square : {false, true}) {
        const size_t first = square ? WJR_TOOM2_SQR_THRESHOLD : WJR_TOOM22_MUL_THRESHOLD;
        const size_t last = square ? WJR_TOOM3_SQR_THRESHOLD : WJR_TOOM33_MUL_THRESHOLD;
        for (size_t n = first; n < last; ++n) {
            SCOPED_TRACE(testing::Message() << n << " square=" << square);
            std::vector<uint64_t> x(n), y(n), actual(2 * n), expected(2 * n);
            std::generate(x.begin(), x.end(), [&] { return rng(); });
            std::generate(y.begin(), y.end(), [&] { return rng(); });
            if (square) {
                sqr(actual.data(), x.data(), n);
                basecase_sqr(expected.data(), x.data(), n);
            } else {
                mul_n(actual.data(), x.data(), y.data(), n);
                basecase_mul_s(expected.data(), x.data(), n, y.data(), n);
            }
            ASSERT_EQ(actual, expected);
        }
    }
}

} // namespace
