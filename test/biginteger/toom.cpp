#include "detail.hpp"

#include <algorithm>
#include <vector>
#include <wjr/biginteger/detail/mul.hpp>
#include <wjr/memory/stack_allocator.hpp>

namespace {

using namespace wjr;

TEST(biginteger, toom2_carry_cancellation) {
    for (size_t n : {4, 5, 22, 33, 34, 35, 44, 67, 68, 83, 88, 92, 123}) {
        const size_t l = (n + 1) / 2;
        for (bool nested : {false, true}) {
            if (nested && n < 8) {
                continue;
            }
            SCOPED_TRACE(testing::Message() << n << " nested=" << nested);
            // With B = 2^(64*half), (B-2)^2 = 4 + (B-4)*B. The low
            // addition carries and the middle subtraction borrows.
            const size_t half = nested ? (l + 1) / 2 : l;
            std::vector<uint64_t> x(n), actual(2 * n), expected(2 * n), scratch(4 * n);
            std::fill_n(x.begin(), half, UINT64_MAX);
            --x[0];
            if (nested) {
                // Equal leading limbs cancel in the difference of the two halves.
                x[n - 1] = x[n - l - 1] = uint64_t{1} << 63;
            }
            const auto y = x;
            basecase_mul_s(expected.data(), x.data(), n, y.data(), n);
            toom22_mul_s(actual.data(), x.data(), n, y.data(), n, scratch.data());
            ASSERT_EQ(actual, expected);
            toom2_sqr(actual.data(), x.data(), n, scratch.data());
            ASSERT_EQ(actual, expected);
        }
    }
}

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

TEST(biginteger, small_rectangular_scratch) {
    std::mt19937_64 rng(2242);
    for (size_t m = WJR_TOOM22_MUL_THRESHOLD; m < WJR_TOOM33_MUL_THRESHOLD; ++m) {
        std::vector<uint64_t> x(5 * m), y(m), actual(6 * m), expected(6 * m);
        std::generate(x.begin(), x.end(), [&] { return rng(); });
        std::generate(y.begin(), y.end(), [&] { return rng(); });
        // Straddle the Karatsuba, Toom-32 and Toom-42 splits, then repeat
        // the widest tail after peeling a full block.
        const size_t a = (5 * m + 3) / 4;
        const size_t b = (7 * m + 3) / 4;
        for (size_t n : {m + 1, a - 1, a, b - 1, b, 2 * m, 3 * m - 1, 3 * m, 5 * m - 1}) {
            SCOPED_TRACE(testing::Message() << n << " x " << m);
            mul_s(actual.data(), x.data(), n, y.data(), m);
            basecase_mul_s(expected.data(), x.data(), n, y.data(), m);
            ASSERT_TRUE(std::equal(expected.begin(), expected.begin() + n + m, actual.begin()));
        }
    }
}

TEST(biginteger, large_rectangular_scratch) {
    constexpr size_t first = WJR_TOOM33_MUL_THRESHOLD;
    constexpr size_t split = std::max<size_t>(first, WJR_TOOM42_TO_TOOM63_MUL_THRESHOLD);
    constexpr size_t limit = stack_allocator_threshold / sizeof(uint64_t);
    // Cover all three remainders with scratch beyond the arena threshold.
    constexpr size_t last_small = 3 * ((limit - 1) / 10);
    std::mt19937_64 rng(6342);
    for (size_t m : {first, first + 1, split - 1, split, split + 1, split + 2, last_small,
                     last_small + 1, last_small + 2, last_small + 3}) {
        if (m < first) {
            continue;
        }
        std::vector<uint64_t> x(7 * m), y(m), actual(8 * m), expected(8 * m);
        std::generate(x.begin(), x.end(), [&] { return rng(); });
        std::generate(y.begin(), y.end(), [&] { return rng(); });
        // Shortest and longest tails after one block and after repeated blocks.
        const size_t start = (5 * m + 1) / 2;
        for (size_t n : {start, 3 * m, start + 2 * m - 1, start + 2 * m, start + 4 * m - 1}) {
            SCOPED_TRACE(testing::Message() << n << " x " << m);
            mul_s(actual.data(), x.data(), n, y.data(), m);
            basecase_mul_s(expected.data(), x.data(), n, y.data(), m);
            ASSERT_TRUE(std::equal(expected.begin(), expected.begin() + n + m, actual.begin()));
        }
    }
}

} // namespace
