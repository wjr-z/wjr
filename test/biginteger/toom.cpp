#include "detail.hpp"

#include <algorithm>
#include <vector>
#include <wjr/biginteger/detail/mul.hpp>
#include <wjr/memory/stack_allocator.hpp>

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

TEST(biginteger, rectangular_toom_dispatch) {
    std::mt19937_64 rng(3263);
    const auto check = [&](size_t m) {
        std::vector<uint64_t> x(3 * m), y(m), actual(4 * m), expected(4 * m);
        std::generate(x.begin(), x.end(), [&] { return rng(); });
        std::generate(y.begin(), y.end(), [&] { return rng(); });

        const auto check_n = [&](size_t n) {
            SCOPED_TRACE(testing::Message() << n << " x " << m);
            mul_s(actual.data(), x.data(), n, y.data(), m);
            basecase_mul_s(expected.data(), x.data(), n, y.data(), m);
            ASSERT_TRUE(std::equal(expected.begin(), expected.begin() + n + m, actual.begin()));
        };

        // Cover every split residue before the Toom-33 crossover.
        if (m < WJR_TOOM44_MUL_THRESHOLD) {
            for (size_t n = m + 1; 6 * n < 7 * m; ++n) {
                check_n(n);
            }
        }

        // Check both sides of each dispatch and block-size boundary.
        for (size_t boundary :
             {m + 1, (7 * m + 5) / 6, (4 * m + 2) / 3, (3 * m + 1) / 2, (5 * m + 2) / 3,
              (7 * m + 3) / 4, (11 * m + 5) / 6, 2 * m, (5 * m + 1) / 2}) {
            check_n(boundary - 1);
            check_n(boundary);
        }
    };

    for (size_t m = WJR_TOOM33_MUL_THRESHOLD; m < WJR_TOOM44_MUL_THRESHOLD; ++m) {
        check(m);
    }
    for (size_t m : {511, 512, 513, 799, 800, 801, 1024}) {
        check(m);
    }
}

TEST(biginteger, blocked_product_overlap) {
    constexpr size_t first = WJR_TOOM33_MUL_THRESHOLD;
    constexpr size_t split = WJR_TOOM42_TO_TOOM63_MUL_THRESHOLD;
    constexpr uint64_t guard = 0x872ba9c45ed1320fULL;
    for (size_t m : {first, first + 1, split - 1, split, split + 1}) {
        if (m < first) {
            continue;
        }

        const size_t start = (5 * m + 1) / 2;
        for (size_t n : {start, 3 * m - 1, 3 * m, 3 * m + 1, start + 2 * m - 1, start + 2 * m,
                         start + 2 * m + 1, 5 * m - 1, 5 * m, start + 4 * m, 9 * m + 1}) {
            SCOPED_TRACE(testing::Message() << n << " x " << m);
            std::vector<uint64_t> x(n, UINT64_MAX), y(m, UINT64_MAX);
            std::vector<uint64_t> actual(n + m + 2, guard), expected(n + m);
            // Force carries across the overlap, then a zero product after the first block.
            for (bool zero_tail : {false, true}) {
                if (zero_tail) {
                    std::fill(x.begin() + 2 * m, x.end(), 0);
                }
                mul_s(actual.data() + 1, x.data(), n, y.data(), m);
                basecase_mul_s(expected.data(), x.data(), n, y.data(), m);
                ASSERT_EQ(actual.front(), guard);
                ASSERT_EQ(actual.back(), guard);
                ASSERT_TRUE(std::equal(expected.begin(), expected.end(), actual.begin() + 1));
            }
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
