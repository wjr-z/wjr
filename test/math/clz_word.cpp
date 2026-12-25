#include <gtest/gtest.h>

#include <bit>
#include <wjr/math/bit.hpp>

static_assert(wjr::countl_zero(uint64_t{0}) == 64);
static_assert(wjr::clz(uint64_t{1} << 32) == 31);

TEST(bit, leading_zeros_word) {
    EXPECT_EQ(wjr::countl_zero(uint64_t{0}), 64);
    for (int i = 0; i < 64; ++i) {
        const auto bit = uint64_t{1} << i;
        for (uint64_t x : {bit, bit - 1, ~bit}) {
            EXPECT_EQ(wjr::countl_zero(x), std::countl_zero(x));
            if (x != 0) {
                EXPECT_EQ(wjr::clz(x), std::countl_zero(x));
            }
        }
    }
}
