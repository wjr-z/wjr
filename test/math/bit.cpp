#include <gtest/gtest.h>

#include <bit>

#include <wjr/math/bit.hpp>

using namespace wjr;

namespace {

template <typename T>
void expect_runtime_counts(T value, int leading_zero, int trailing_zero, int leading_one,
                           int trailing_one) {
    EXPECT_EQ(countl_zero(value), leading_zero);
    EXPECT_EQ(countr_zero(value), trailing_zero);
    EXPECT_EQ(countl_one(value), leading_one);
    EXPECT_EQ(countr_one(value), trailing_one);
}

template <typename T>
void expect_constant_counts(T value, int leading_zero, int trailing_zero, int leading_one,
                            int trailing_one) {
    EXPECT_EQ(constant::countl_zero(value), leading_zero);
    EXPECT_EQ(constant::countr_zero(value), trailing_zero);
    EXPECT_EQ(constant::countl_one(value), leading_one);
    EXPECT_EQ(constant::countr_one(value), trailing_one);
}

template <typename T>
void expect_bit_rounding(T value, int width, T ceil, T floor) {
    EXPECT_EQ(constant::bit_width(value), width);
    EXPECT_EQ(constant::bit_ceil(value), ceil);
    EXPECT_EQ(constant::bit_floor(value), floor);
    EXPECT_EQ(bit_width(value), width);
    EXPECT_EQ(bit_ceil(value), ceil);
    EXPECT_EQ(bit_floor(value), floor);
}

template <typename T>
void expect_bits(T value, int leading_zero, int trailing_zero, int leading_one, int trailing_one,
                 int width, T ceil, T floor) {
    expect_runtime_counts(value, leading_zero, trailing_zero, leading_one, trailing_one);
    expect_constant_counts(value, leading_zero, trailing_zero, leading_one, trailing_one);
    expect_bit_rounding(value, width, ceil, floor);
}

} // namespace

TEST(bit, uint8_boundaries) {
    expect_bits<uint8_t>(0, 8, 8, 0, 0, 0, 1, 0);
    expect_bits<uint8_t>(1, 7, 0, 0, 1, 1, 1, 1);
    expect_bits<uint8_t>(0x0f, 4, 0, 0, 4, 4, 0x10, 0x08);
    expect_bits<uint8_t>(0x80, 0, 7, 1, 0, 8, 0x80, 0x80);
}

TEST(bit, wider_values) {
    expect_bits<uint32_t>(0x0001'0000U, 15, 16, 0, 0, 17, 0x0001'0000U, 0x0001'0000U);
    expect_bits<uint64_t>(0x8000'0000'0000'0000ULL, 0, 63, 1, 0, 64, 0x8000'0000'0000'0000ULL,
                          0x8000'0000'0000'0000ULL);
}

TEST(bit, narrow_counts) {
    for (unsigned i = 0; i <= UINT16_MAX; ++i) {
        const auto x = static_cast<uint16_t>(i);
        ASSERT_EQ(wjr::popcount(x), std::popcount(x));
        ASSERT_EQ(wjr::countl_zero(x), std::countl_zero(x));
        ASSERT_EQ(wjr::countr_zero(x), std::countr_zero(x));
        ASSERT_EQ(wjr::bit_floor(x), std::bit_floor(x));
        if (x != 0) {
            ASSERT_EQ(wjr::clz(x), std::countl_zero(x));
            ASSERT_EQ(wjr::ctz(x), std::countr_zero(x));
        }
    }
}

TEST(bit, single_bit) {
    EXPECT_FALSE(has_single_bit(uint8_t(0)));
    EXPECT_TRUE(has_single_bit(uint8_t(1)));
    EXPECT_FALSE(has_single_bit(uint8_t(3)));
    EXPECT_TRUE(has_single_bit(uint8_t(0x80)));
    EXPECT_FALSE(has_single_bit(uint8_t(0xff)));
}

TEST(bit, bit_cast_preserves_representation) {
    const int32_t value = -1;
    EXPECT_EQ(wjr::bit_cast<uint32_t>(value), UINT32_MAX);
    EXPECT_EQ(wjr::bit_cast<int32_t>(UINT32_MAX), value);
}

#if defined(__cpp_lib_bit_cast) && __cpp_lib_bit_cast >= 201806L
namespace {
struct non_default_constructible {
    non_default_constructible() = delete;
    constexpr explicit non_default_constructible(int32_t input) : value(input) {}
    int32_t value;
};

static_assert(wjr::bit_cast<uint32_t>(int32_t(-1)) == UINT32_MAX);
static_assert(wjr::bit_cast<non_default_constructible>(int32_t(42)).value == 42);
} // namespace
#endif