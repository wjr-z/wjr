/**
 * @file popcount.hpp
 * @brief Population count (count set bits) operations
 * @author wjr
 *
 * Provides functions to count the number of set bits in integers.
 * Uses compiler intrinsics or optimized fallback implementations.
 */

#ifndef WJR_MATH_POPCOUNT_HPP__
#define WJR_MATH_POPCOUNT_HPP__

#include <bit>
#include <type_traits>

#include <wjr/concept/integral.hpp>
#include <wjr/math/detail.hpp>

#if WJR_HAS_SIMD(POPCNT)

    #if WJR_HAS_BUILTIN(__builtin_popcount)
        #define WJR_HAS_BUILTIN_POPCOUNT WJR_HAS_DEF
    #elif defined(_MSC_VER)
        #define WJR_HAS_BUILTIN_POPCOUNT WJR_HAS_SIMD_DEF
    #endif

#endif

namespace wjr {

#if !WJR_HAS_BUILTIN(POPCOUNT)

namespace math_detail {

template <typename T, T seed>
class de_bruijn {
public:
    constexpr static uint8_t digits = std::numeric_limits<T>::digits;
    constexpr static uint8_t mv = digits == 32 ? 27 : 58;
    constexpr de_bruijn() noexcept : lookup(), lookupr() { initialize(); }

    constexpr int get(T idx) const noexcept { return lookup[(idx * seed) >> mv]; }
    constexpr int getr(T idx) const noexcept { return lookupr[(idx * seed) >> mv]; }

private:
    constexpr void initialize() noexcept {
        for (uint8_t i = 0; i < digits; ++i) {
            const auto idx = (seed << i) >> mv;
            lookup[idx] = i;
            lookupr[idx] = i == 0 ? 0U : digits - i;
        }
    }

    uint8_t lookup[digits];
    uint8_t lookupr[digits];
};

inline constexpr de_bruijn<uint32_t, 0x077C'B531> de_bruijn32 = {};
inline constexpr de_bruijn<uint64_t, 0x03f7'9d71'b4ca'8b09> de_bruijn64 = {};

} // namespace math_detail

#endif

template <typename T>
WJR_CONST WJR_INTRINSIC_CONSTEXPR int fallback_popcount(T x) noexcept {
    constexpr auto nd = std::numeric_limits<T>::digits;
    if constexpr (nd < 32) {
        return fallback_popcount(static_cast<uint32_t>(x));
    } else {
        if constexpr (nd == 32) {
            x -= (x >> 1) & 0x5555'5555;
            x = (x & 0x3333'3333) + ((x >> 2) & 0x3333'3333);
            x = (x + (x >> 4)) & 0x0f0f'0f0f;
            return (x * 0x0101'0101) >> 24;
        } else {
            x -= (x >> 1) & 0x5555'5555'5555'5555;
            x = (x & 0x3333'3333'3333'3333) + ((x >> 2) & 0x3333'3333'3333'3333);
            x = (x + (x >> 4)) & 0x0f0f'0f0f'0f0f'0f0f;
            return (x * 0x0101'0101'0101'0101) >> 56;
        }
    }
}

namespace constant {
template <typename T>
constexpr int popcount(T x) noexcept {
    return fallback_popcount(x);
}
} // namespace constant

template <typename T>
WJR_CONST WJR_INTRINSIC_CONSTEXPR20 int popcount_impl(T x) noexcept {
#if defined(WJR_COMPILER_GCC) && !WJR_HAS_BUILTIN(POPCOUNT)
    // GCC can lower std::popcount to an out-of-line libgcc call on baseline targets.
    return fallback_popcount(x);
#else
    // Widen narrow operands on MSVC to avoid a partial-register POPCNT.
    using U = std::make_unsigned_t<T>;
    #if defined(WJR_COMPILER_MSVC) && defined(WJR_ARCH_X86)
    if constexpr (sizeof(U) < sizeof(unsigned)) {
        return std::popcount(static_cast<unsigned>(x));
    }
    #endif
    return std::popcount(static_cast<U>(x));
#endif
}

#if WJR_HAS_BUILTIN(POPCOUNT)
template <typename T>
WJR_CONST WJR_INTRINSIC_INLINE int builtin_popcount(T x) noexcept {
    return popcount_impl(x);
}
#endif

#if defined(WJR_COMPILER_MSVC) && defined(WJR_ARCH_X86) && !WJR_HAS_SIMD(AVX2)
// Import the STL overload directly so MSVC can inline its runtime POPCNT dispatch
// in word loops. Keep the wider WJR character-type domain below.
using std::popcount;
template <nonbool_unsigned_integral T>
requires(!requires(T value) { std::popcount(value); })
WJR_CONST WJR_INTRINSIC_CONSTEXPR20 int popcount(T x) noexcept {
    return popcount_impl(x);
}
#else
/**
 * @brief Count the number of set bits (population count)
 *
 * Returns the number of bits that are set to 1 in the binary representation
 * of x. Equivalent to C++20 std::popcount.
 *
 * @tparam T Unsigned integral type
 * @param[in] x Value to count bits
 * @return int Number of set bits (0 to digits)
 */
template <nonbool_unsigned_integral T>
WJR_CONST WJR_INTRINSIC_CONSTEXPR20 int popcount(T x) noexcept {
    return popcount_impl(x);
}
#endif

} // namespace wjr

#endif // WJR_MATH_POPCOUNT_HPP__