/**
 * @file clz.hpp
 * @brief Count leading zeros operations
 * @author wjr
 *
 * Provides functions to count the number of leading zero bits in integers.
 * Uses compiler intrinsics when available for optimal performance.
 */

#ifndef WJR_MATH_CLZ_HPP__
#define WJR_MATH_CLZ_HPP__

#include <bit>

#include "wjr/config/attribute.hpp"
#include <wjr/assert.hpp>
#include <wjr/concept/integral.hpp>
#include <wjr/math/popcount.hpp>

#if WJR_HAS_BUILTIN(__builtin_clz)
    #define WJR_HAS_BUILTIN_CLZ WJR_HAS_DEF
#elif defined(_MSC_VER) && (defined(WJR_ARCH_X86) || defined(WJR_ARCH_ANY_ARM))
    #define WJR_HAS_BUILTIN_CLZ WJR_HAS_SIMD_DEF
#endif

#if WJR_HAS_BUILTIN(CLZ) == WJR_SIMD_DEF_VAR
    #include <wjr/arch/x86/simd/intrin.hpp>
#endif

#if WJR_HAS_BUILTIN(CLZ) || !WJR_HAS_BUILTIN(POPCOUNT)
    #define WJR_CLZ_NOT_FULL
#endif

namespace wjr {

namespace math_detail {
// On MSVC x64, /arch:AVX2 selects LZCNT in <bit> without a runtime ISA check.
// Narrower operands can require additional width adjustments.
template <typename T>
inline constexpr bool use_std_countl_zero =
#if defined(WJR_COMPILER_MSVC) && defined(WJR_ARCH_X86_64) && WJR_HAS_SIMD(AVX2)
    std::numeric_limits<T>::digits == 64;
#else
    false;
#endif
} // namespace math_detail

namespace constant {
template <typename T>
WJR_CONST constexpr int clz(T x) noexcept {
    constexpr auto nd = std::numeric_limits<T>::digits;

    x |= (x >> 1);
    x |= (x >> 2);
    x |= (x >> 4);

    if constexpr (nd >= 16) {
        x |= (x >> 8);
    }

    if constexpr (nd >= 32) {
        x |= (x >> 16);
    }

    if constexpr (nd >= 64) {
        x |= (x >> 32);
    }

    return constant::popcount(static_cast<T>(~x));
}
} // namespace constant

template <typename T>
WJR_CONST WJR_INTRINSIC_CONSTEXPR20 int fallback_clz(T x) noexcept {
    constexpr auto nd = std::numeric_limits<T>::digits;

#if !WJR_HAS_BUILTIN(POPCOUNT)
    if constexpr (nd >= 32) {
#endif
        x |= (x >> 1);
        x |= (x >> 2);
        x |= (x >> 4);

        if constexpr (nd >= 16) {
            x |= (x >> 8);
        }

        if constexpr (nd >= 32) {
            x |= (x >> 16);
        }

        if constexpr (nd >= 64) {
            x |= (x >> 32);
        }
#if !WJR_HAS_BUILTIN(POPCOUNT)
    }
#endif

#if WJR_HAS_BUILTIN(POPCOUNT)
    return popcount<T>(~x);
#else
    if constexpr (nd < 32) {
        return fallback_clz(static_cast<uint32_t>(x)) - (32 - nd);
    } else {
        ++x;

        if constexpr (nd <= 32) {
            return math_detail::de_bruijn32.getr(x);
        } else if constexpr (nd <= 64) {
            return math_detail::de_bruijn64.getr(x);
        } else {
            static_assert(nd <= 64, "not support yet");
        }
    }
#endif
}

#if WJR_HAS_BUILTIN(CLZ)

template <typename T>
WJR_CONST WJR_INTRINSIC_INLINE int builtin_clz(T x) noexcept {
    constexpr auto nd = std::numeric_limits<T>::digits;
    if constexpr (nd < 32) {
        return builtin_clz(static_cast<uint32_t>(x)) - (32 - nd);
    } else {
    #if WJR_HAS_BUILTIN(CLZ) == 1
        if constexpr (nd <= std::numeric_limits<unsigned int>::digits) {
            constexpr auto delta = std::numeric_limits<unsigned int>::digits - nd;
            return __builtin_clz(static_cast<unsigned int>(x)) - delta;
        } else if constexpr (nd <= std::numeric_limits<unsigned long>::digits) {
            constexpr auto delta = std::numeric_limits<unsigned long>::digits - nd;
            return __builtin_clzl(static_cast<unsigned long>(x)) - delta;
        } else if constexpr (nd <= std::numeric_limits<unsigned long long>::digits) {
            constexpr auto delta = std::numeric_limits<unsigned long long>::digits - nd;
            return __builtin_clzll(static_cast<unsigned long long>(x)) - delta;
        } else {
            static_assert(nd <= 64, "not supported yet");
        }
    #else
        if constexpr (nd == 32) {
            unsigned long result;
            (void)_BitScanReverse(&result, x);
            return 31 - result;
        } else {
            unsigned long result;
            (void)_BitScanReverse64(&result, x);
            return 63 - result;
        }
    #endif
    }
}

#endif

/// @brief Count leading zeros of a nonzero value.
/// @pre x != 0. Use countl_zero when zero is possible.
template <nonbool_unsigned_integral T>
WJR_CONST WJR_INTRINSIC_CONSTEXPR20 int clz(T x) noexcept {
    if constexpr (math_detail::use_std_countl_zero<T>) {
        return std::countl_zero(static_cast<uint64_t>(x));
    }

    int ans = 0;
#if WJR_HAS_BUILTIN(CLZ)
    if (is_constant_evaluated()) {
        ans = fallback_clz(x);
    } else {
        ans = builtin_clz(x);
    }
#else
    ans = fallback_clz(x);
#endif

#if defined(WJR_CLZ_NOT_FULL)
    WJR_ASSUME(ans >= 0 && ans < std::numeric_limits<T>::digits);
#else
    WJR_ASSUME(ans >= 0 && ans <= std::numeric_limits<T>::digits);
#endif

    return ans;
}

} // namespace wjr

#endif // WJR_MATH_CLZ_HPP__