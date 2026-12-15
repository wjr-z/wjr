#include <gtest/gtest.h>

#include <bit>
#include <wjr/math/popcount.hpp>

static_assert(wjr::popcount(char16_t{0x8001}) == 2);
static_assert(wjr::popcount(char32_t{0x80000001}) == 2);

#if WJR_HAS_FEATURE(INT128)
namespace {
template <typename T>
constexpr bool wide_popcount() {
    if constexpr (wjr::nonbool_unsigned_integral<T>) {
        constexpr T high = T{1} << 100;
        return wjr::popcount(high) == 1 && wjr::popcount(high | 3) == 3 &&
               wjr::popcount(~T{0}) == 128 && wjr::constant::popcount(high | 1) == 2;
    }
    return true;
}
static_assert(wide_popcount<__uint128_t>());
} // namespace
#endif

TEST(bit, popcount_dispatch) {
    for (unsigned i = 0; i <= UINT16_MAX; ++i) {
        const auto x = static_cast<uint16_t>(i);
        ASSERT_EQ(wjr::popcount(x), std::popcount(x));
        ASSERT_EQ(wjr::popcount(static_cast<char16_t>(x)), std::popcount(x));
        const auto word = (uint64_t{x} << 48) | (uint64_t{x} << 16) | 1;
        ASSERT_EQ(wjr::popcount(word), 2 * std::popcount(x) + 1);
    }
}
