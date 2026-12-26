#ifndef WJR_ARCH_X86_BIGINTEGER_DETAIL_MUL_1_HPP__
#define WJR_ARCH_X86_BIGINTEGER_DETAIL_MUL_1_HPP__

#include <wjr/math/mul.hpp>

namespace wjr {

#if defined(__BMI2__)
    #if WJR_HAS_FEATURE(GCC_STYLE_INLINE_ASM)
        #define WJR_HAS_BUILTIN_ASM_MUL_1 WJR_HAS_DEF
    #elif defined(WJR_ENABLE_ASSEMBLY)
        #define WJR_HAS_BUILTIN_ASM_MUL_1 WJR_HAS_ASSEMBLY_DEF
    #endif
#endif

#if WJR_HAS_BUILTIN(ASM_MUL_1)

    #if WJR_HAS_BUILTIN(ASM_MUL_1) == 1
extern WJR_ALL_NONNULL uint64_t __wjr_asm_mul_1(uint64_t *dst, const uint64_t *src, size_t n,
                                                uint64_t rdx) noexcept;
    #else
extern "C" WJR_ALL_NONNULL WJR_MS_ABI uint64_t __wjr_asm_mul_1(uint64_t *dst, const uint64_t *src,
                                                               size_t n, uint64_t rdx) noexcept;
    #endif

    #if WJR_HAS_FEATURE(GCC_STYLE_INLINE_ASM)
namespace biginteger_detail {

WJR_INTRINSIC_CONSTEXPR20 uint64_t mulx_limb(uint64_t x, uint64_t ml, uint64_t &hi) noexcept {
    if (is_constant_evaluated()) {
        return fallback_mul64(x, ml, hi);
    }

    // A register input avoids Clang spilling the operand for an "rm" constraint.
    uint64_t lo;
    asm("mulx{q %2, %0, %1| %1, %0, %2}" : "=r"(lo), "=r"(hi) : "r"(x), "d"(ml));
    return lo;
}

/// @pre n is 1 or 2, with the same overlap contract as mul_1.
WJR_INTRINSIC_CONSTEXPR20 uint64_t mul_1_short(uint64_t *dst, const uint64_t *src, size_t n,
                                               uint64_t ml) noexcept {
    uint64_t carry;
    dst[0] = mulx_limb(src[0], ml, carry);
    if (n == 1) {
        return carry;
    }

    uint64_t hi;
    const uint64_t lo = mulx_limb(src[1], ml, hi);
    const uint64_t sum = lo + carry;
    dst[1] = sum;
    return hi + (sum < lo);
}

} // namespace biginteger_detail
    #endif

WJR_INTRINSIC_INLINE uint64_t asm_mul_1(uint64_t *dst, const uint64_t *src, size_t n,
                                        uint64_t rdx) noexcept {
    #if WJR_HAS_FEATURE(GCC_STYLE_INLINE_ASM)
    // Bypass the assembly jump table only for known short products.
    if (WJR_BUILTIN_CONSTANT_P(n) && n <= 2) {
        return biginteger_detail::mul_1_short(dst, src, n, rdx);
    }
    #endif

    return __wjr_asm_mul_1(dst, src, n, rdx);
}

#endif

} // namespace wjr

#endif // WJR_ARCH_X86_BIGINTEGER_DETAIL_MUL_1_HPP__
