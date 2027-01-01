#include <bit>

#include <wjr/memory/copy.hpp>
#include <wjr/memory/stack_allocator.hpp>

#include "mul-helper.hpp"

namespace wjr {

namespace {
inline constexpr size_t toom22_mul_threshold = WJR_TOOM22_MUL_THRESHOLD;
inline constexpr size_t toom33_mul_threshold = WJR_TOOM33_MUL_THRESHOLD;
inline constexpr size_t toom44_mul_threshold = WJR_TOOM44_MUL_THRESHOLD;
inline constexpr size_t toom55_mul_threshold = WJR_TOOM55_MUL_THRESHOLD;
inline constexpr size_t toom32_to_toom43_mul_threshold = WJR_TOOM32_TO_TOOM43_MUL_THRESHOLD;
inline constexpr size_t toom32_to_toom53_mul_threshold = WJR_TOOM32_TO_TOOM53_MUL_THRESHOLD;
inline constexpr size_t toom42_to_toom53_mul_threshold = WJR_TOOM42_TO_TOOM53_MUL_THRESHOLD;
inline constexpr size_t toom42_to_toom63_mul_threshold = WJR_TOOM42_TO_TOOM63_MUL_THRESHOLD;

inline constexpr size_t toom2_sqr_threshold = WJR_TOOM2_SQR_THRESHOLD;
inline constexpr size_t toom3_sqr_threshold = WJR_TOOM3_SQR_THRESHOLD;
inline constexpr size_t toom4_sqr_threshold = WJR_TOOM4_SQR_THRESHOLD;
inline constexpr size_t toom5_sqr_threshold = WJR_TOOM5_SQR_THRESHOLD;

// todo: itch ...

// After peeling 2*m blocks, n < 3*m. Toom-32/42 need at most
// 4*ceil((3*m-1)/4) limbs. Allow up to three extra limbs to skip rounding.
// For Toom-22, l = ceil(n/2) <= (5*m+3)/8. The high child fits by induction:
// 2*l + 3*(m-l) + 2 <= 3*m+2. Balanced children need S(l) <= 8*l/3
// (check l <= 6, then induct), so 2*l + S(l) <= 3*m+2 as well.
constexpr size_t toom22_s_itch(size_t m) noexcept { return 3 * m + 2; }

// The three products share a tail: S(n) = 2*l + S(l), l = ceil(n/2),
// with S(n) = 0 below Threshold. Bound S by 2*n plus a constant.
template <size_t Threshold, size_t Next>
constexpr size_t toom2_itch(size_t n) noexcept {
    if constexpr (Next <= Threshold) {
        return 0; // Empty dispatch interval.
    } else {
        static_assert(Threshold >= 2, "Karatsuba must stop before splitting a single limb");
        // Split d+1 occurs iff n-1 >= (Threshold-1)*2^d. Maximize at n = Next-1.
        constexpr size_t depth = std::bit_width((Next - 2) / (Threshold - 1));
        // Each earlier odd split costs two limbs. The last saves 2*floor(Threshold/2)
        // or more. Equality holds at n = 1 + (Threshold-1)*2^(depth-1).
        return 2 * n + 2 * (depth - 1) - 2 * (Threshold / 2);
    }
}

constexpr size_t toom22_n_itch(size_t n) noexcept {
    return toom2_itch<toom22_mul_threshold, toom33_mul_threshold>(n);
}

constexpr size_t toom2_sqr_itch(size_t n) noexcept {
    return toom2_itch<toom2_sqr_threshold, toom3_sqr_threshold>(n);
}

constexpr size_t toom63_s_itch(size_t n, size_t m) noexcept {
    return 10 * (n >= 2 * m ? (n + 5) / 6 : (m + 2) / 3);
}

constexpr size_t toom_rect_itch(size_t m) noexcept {
    // Share one bound instead of allocating separately in every branch.
    // Toom-32/42 use 4 blocks of at most ceil(5*m/8) limbs.
    // Toom-43/53 use 6 blocks of ceil(max(n/p, m/3)) limbs. With 2*n < 3*m
    // or 6*n < 11*m respectively, 6*ceil(n/p) is at most (9*m+15)/4
    // or (11*m+23)/5. Both fit 5*m/2+4, as does 6*ceil(m/3).
    return 2 * m + m / 2 + 4;
}

// Toom-3 uses scratch only for w1 and w3, each with 2*ceil(n/3) limbs,
// where n is the length of the longer operand.
// Children allocate separately. Since 4*ceil(n/3) <= 4*(n+2)/3 <= 11*(n+2)/8,
// truncating the shift-based bound still covers both buffers.
constexpr size_t toom33_n_itch(size_t n) noexcept { return 11 * (n + 2) / 8; }

// Toom-4 splits the longer operand n, even for unequal products. Only w1, w3
// and w5 use scratch (2*l limbs each). Recursive calls allocate separately.
constexpr size_t toom44_n_itch(size_t n) noexcept { return 6 * ((n + 3) / 4); }

// Split the longer operand into blocks of l = ceil(n/5). The four odd
// products occupy 8*l limbs. Evaluation (t1, t2) and nine-point interpolation
// (tmp) share the last 2*l limbs. Recursive products allocate separately.
constexpr size_t toom55_n_itch(size_t n) noexcept { return 10 * ((n + 4) / 5); }

template <typename T>
WJR_INTRINSIC_INLINE uint64_t *_mul_s_allocate(T &al, WJR_MAYBE_UNUSED size_t n) noexcept {
    if constexpr (std::is_same_v<T, uint64_t *>) {
        return al;
    } else {
        return al.template allocate<uint64_t>(n);
    }
}

WJR_INTRINSIC_INLINE void _inline_mul_n_impl(uint64_t *WJR_RESTRICT dst, const uint64_t *src0,
                                             const uint64_t *src1, size_t n,
                                             uint64_t *stk) noexcept {
    WJR_ASSERT_ASSUME(n >= 1);
    WJR_ASSERT_L2(WJR_IS_SEPARATE_P(dst, n * 2, src0, n));
    WJR_ASSERT_L2(WJR_IS_SEPARATE_P(dst, n * 2, src1, n));

    if (n < toom22_mul_threshold) {
        return basecase_mul_s(dst, src0, n, src1, n);
    }

    return toom22_mul_s(dst, src0, n, src1, n, stk);
}

WJR_INTRINSIC_INLINE void _inline_sqr_impl(uint64_t *WJR_RESTRICT dst, const uint64_t *src,
                                           size_t n, uint64_t *stk) noexcept {
    WJR_ASSERT_ASSUME(n >= 1);
    WJR_ASSERT_L2(WJR_IS_SEPARATE_P(dst, n * 2, src, n));

    if (n < toom2_sqr_threshold) {
        return basecase_sqr(dst, src, n);
    }

    return toom2_sqr(dst, src, n, stk);
}

} // namespace

namespace {
void _toom22_mul_s_impl(uint64_t *WJR_RESTRICT dst, const uint64_t *src0, size_t n,
                        const uint64_t *src1, size_t m, uint64_t *stk) noexcept {
    WJR_ASSERT_ASSUME(m >= 1);
    WJR_ASSERT_ASSUME(n >= m);
    WJR_ASSERT_L2(WJR_IS_SEPARATE_P(dst, n + m, src0, n));
    WJR_ASSERT_L2(WJR_IS_SEPARATE_P(dst, n + m, src1, m));

    if (m < toom22_mul_threshold) {
        return basecase_mul_s(dst, src0, n, src1, m);
    }

    if (n >= 3 * m) {
        unique_stack_allocator stkal;
        uint64_t *tmp = _mul_s_allocate(stkal, (4 * m));

        toom42_mul_s(dst, src0, 2 * m, src1, m, stk);
        n -= 2 * m;
        src0 += 2 * m;
        dst += 2 * m;

        uint64_t cf = 0;

        while (n >= 3 * m) {
            toom42_mul_s(tmp, src0, 2 * m, src1, m, stk);
            n -= 2 * m;
            src0 += 2 * m;

            cf = addc_n(dst, dst, tmp, m, cf);
            copy_restrict(tmp + m, tmp + 3 * m, dst + m);
            cf = addc_1(dst + m, dst + m, 2 * m, 0, cf);

            dst += 2 * m;
        }

        if (4 * n < 5 * m) {
            toom22_mul_s(tmp, src0, n, src1, m, stk);
        } else if (4 * n < 7 * m) {
            toom32_mul_s(tmp, src0, n, src1, m, stk);
        } else {
            toom42_mul_s(tmp, src0, n, src1, m, stk);
        }

        cf = addc_n(dst, dst, tmp, m, cf);
        copy_restrict(tmp + m, tmp + m + n, dst + m);
        cf = addc_1(dst + m, dst + m, n, 0, cf);
        WJR_ASSERT(cf == 0);
    } else {
        if (4 * n < 5 * m) {
            toom22_mul_s(dst, src0, n, src1, m, stk);
        } else if (4 * n < 7 * m) {
            toom32_mul_s(dst, src0, n, src1, m, stk);
        } else {
            toom42_mul_s(dst, src0, n, src1, m, stk);
        }
    }
}

} // namespace

void _mul_s_impl(uint64_t *WJR_RESTRICT dst, const uint64_t *src0, size_t n, const uint64_t *src1,
                 size_t m) noexcept {
    WJR_ASSERT_ASSUME(m >= 1);
    WJR_ASSERT_ASSUME(n >= m);
    WJR_ASSERT_L2(WJR_IS_SEPARATE_P(dst, n + m, src0, n));
    WJR_ASSERT_L2(WJR_IS_SEPARATE_P(dst, n + m, src1, m));

    if (m < toom22_mul_threshold) {
        return basecase_mul_s(dst, src0, n, src1, m);
    }

    unique_stack_allocator stkal;

    if (m < toom33_mul_threshold) {
        uint64_t *stk = _mul_s_allocate(stkal, toom22_s_itch(m));

        if (n >= 3 * m) {
            uint64_t *tmp = _mul_s_allocate(stkal, (4 * m));

            toom42_mul_s(dst, src0, 2 * m, src1, m, stk);
            n -= 2 * m;
            src0 += 2 * m;
            dst += 2 * m;

            uint64_t cf = 0;

            while (n >= 3 * m) {
                toom42_mul_s(tmp, src0, 2 * m, src1, m, stk);
                n -= 2 * m;
                src0 += 2 * m;

                cf = addc_n(dst, dst, tmp, m, cf);
                copy_restrict(tmp + m, tmp + 3 * m, dst + m);
                cf = addc_1(dst + m, dst + m, 2 * m, 0, cf);

                dst += 2 * m;
            }

            if (4 * n < 5 * m) {
                toom22_mul_s(tmp, src0, n, src1, m, stk);
            } else if (4 * n < 7 * m) {
                toom32_mul_s(tmp, src0, n, src1, m, stk);
            } else {
                toom42_mul_s(tmp, src0, n, src1, m, stk);
            }

            cf = addc_n(dst, dst, tmp, m, cf);
            copy_restrict(tmp + m, tmp + m + n, dst + m);
            cf = addc_1(dst + m, dst + m, n, 0, cf);
            WJR_ASSERT(cf == 0);
        } else {
            if (4 * n < 5 * m) {
                toom22_mul_s(dst, src0, n, src1, m, stk);
            } else if (4 * n < 7 * m) {
                toom32_mul_s(dst, src0, n, src1, m, stk);
            } else {
                toom42_mul_s(dst, src0, n, src1, m, stk);
            }
        }

        return;
    }

    do {
        if (m < toom44_mul_threshold)
            break;

        if (m < toom55_mul_threshold) {
            if (!toom44_ok(n, m))
                break;

            uint64_t *stk = _mul_s_allocate(stkal, toom44_n_itch(n));
            toom44_mul_s(dst, src0, n, src1, m, stk);
            return;
        }

        if (((n + m) >> 1) >= WJR_MUL_FFT_THRESHOLD && 3 * m >= WJR_MUL_FFT_THRESHOLD)
            goto FFT_MUL;

        if (!toom55_ok(n, m))
            break;

        uint64_t *stk = _mul_s_allocate(stkal, toom55_n_itch(n));
        toom55_mul_s(dst, src0, n, src1, m, stk);
        return;
    } while (0);

    if (2 * n >= 5 * m) {
        // Full blocks reuse scratch. For 2*m by m, Toom-42 reserves 4*l with
        // l = ceil(m/2), Toom-63 reserves 10*l with l = ceil(m/3).
        const bool use42 = m < toom42_to_toom63_mul_threshold;
        const size_t scratch = use42 ? 4 * ((m + 1) / 2) : 10 * ((m + 2) / 3);

        // Save the high m limbs before overwriting them with the next product.
        // A second full block exists iff 2*(n-2*m) >= 5*m. Otherwise the
        // overlap buffer can wait until the block workspace is released.
        uint64_t *overlap = 2 * n >= 9 * m ? _mul_s_allocate(stkal, m) : nullptr;
        uint64_t cf = 0;
        {
            // Release the full-block workspace before the recursive tail product.
            auto blocks = stkal.make_scope();
            uint64_t *stk = _mul_s_allocate(blocks, scratch);

            if (use42) {
                toom42_mul_s(dst, src0, 2 * m, src1, m, stk);
            } else {
                toom63_mul_s(dst, src0, 2 * m, src1, m, stk);
            }

            n -= 2 * m;
            src0 += 2 * m;
            dst += 2 * m;

            while (2 * n >= 5 * m) {
                copy_restrict(dst, dst + m, overlap);
                if (use42) {
                    toom42_mul_s(dst, src0, 2 * m, src1, m, stk);
                } else {
                    toom63_mul_s(dst, src0, 2 * m, src1, m, stk);
                }
                cf = addc_s(dst, dst, 3 * m, overlap, m, cf);
                n -= 2 * m;
                src0 += 2 * m;
                dst += 2 * m;
            }
        }

        if (overlap == nullptr) {
            overlap = _mul_s_allocate(stkal, m);
        }
        copy_restrict(dst, dst + m, overlap);
        if (n >= m) {
            mul_s(dst, src0, n, src1, m);
        } else {
            mul_s(dst, src1, m, src0, n);
        }
        cf = addc_s(dst, dst, n + m, overlap, m, cf);
        WJR_ASSERT(cf == 0);
    } else {
        if (6 * n < 7 * m) {
            uint64_t *stk = _mul_s_allocate(stkal, toom33_n_itch(n));
            return toom33_mul_s(dst, src0, n, src1, m, stk);
        }

        const bool wide = 6 * n >= 11 * m;
        if (wide && m >= toom42_to_toom63_mul_threshold) {
            uint64_t *stk = _mul_s_allocate(stkal, toom63_s_itch(n, m));
            return toom63_mul_s(dst, src0, n, src1, m, stk);
        }

        uint64_t *stk = _mul_s_allocate(stkal, toom_rect_itch(m));
        if (wide) {
            toom42_mul_s(dst, src0, n, src1, m, stk);
        } else if (2 * n < 3 * m) {
            if (m < toom32_to_toom43_mul_threshold) {
                toom32_mul_s(dst, src0, n, src1, m, stk);
            } else {
                toom43_mul_s(dst, src0, n, src1, m, stk);
            }
        } else {
            if (4 * n < 7 * m) {
                if (m < toom32_to_toom53_mul_threshold) {
                    toom32_mul_s(dst, src0, n, src1, m, stk);
                } else {
                    toom53_mul_s(dst, src0, n, src1, m, stk);
                }
            } else {
                if (m < toom42_to_toom53_mul_threshold) {
                    toom42_mul_s(dst, src0, n, src1, m, stk);
                } else {
                    toom53_mul_s(dst, src0, n, src1, m, stk);
                }
            }
        }
    }

    return;

FFT_MUL:

    if (n >= 8 * m) {
        uint64_t *tmp;

        /* The maximum tmp usage is for the mpn_mul result.  */
        tmp = stkal.template allocate<uint64_t>(9 * m >> 1);

        fft_mul(dst, src0, 3 * m, src1, m);
        n -= 3 * m;
        src0 += 3 * m;
        dst += 3 * m;

        uint64_t cf = 0;

        while (2 * n >= 7 * m) { /* n >= 3.5vn  */
            fft_mul(tmp, src0, 3 * m, src1, m);
            n -= 3 * m;
            src0 += 3 * m;

            cf = addc_n(dst, dst, tmp, m, cf);
            copy_restrict(tmp + m, tmp + 4 * m, dst + m);
            cf = addc_1(dst + m, dst + m, 3 * m, 0, cf);

            dst += 3 * m;
        }

        /* m / 2 <= n < 3.5vn */

        if (n < m)
            mul_s(tmp, src1, m, src0, n);
        else
            mul_s(tmp, src0, n, src1, m);

        cf = addc_n(dst, dst, tmp, m, cf);
        copy_restrict(tmp + m, tmp + m + n, dst + m);
        cf = addc_1(dst + m, dst + m, n, 0, cf);
        WJR_ASSERT(cf == 0);
    } else {
        fft_mul(dst, src0, n, src1, m);
    }
}

void _mul_n_impl(uint64_t *WJR_RESTRICT dst, const uint64_t *src0, const uint64_t *src1,
                 size_t n) noexcept {
    WJR_ASSERT_ASSUME(n >= 1);
    WJR_ASSERT_L2(WJR_IS_SEPARATE_P(dst, n * 2, src0, n));
    WJR_ASSERT_L2(WJR_IS_SEPARATE_P(dst, n * 2, src1, n));

    if (n < toom22_mul_threshold) {
        return basecase_mul_s(dst, src0, n, src1, n);
    }

    unique_stack_allocator stkal;

    if (n < toom33_mul_threshold) {
        uint64_t *stk = stkal.allocate<uint64_t>(toom22_n_itch(n));
        return toom22_mul_s(dst, src0, n, src1, n, stk);
    }

    if (n < toom44_mul_threshold) {
        uint64_t *stk = _mul_s_allocate(stkal, toom33_n_itch(n));
        return toom33_mul_s(dst, src0, n, src1, n, stk);
    }

    if (n < toom55_mul_threshold) {
        uint64_t *stk = _mul_s_allocate(stkal, toom44_n_itch(n));
        return toom44_mul_s(dst, src0, n, src1, n, stk);
    }

    if (n < WJR_MUL_FFT_THRESHOLD) {
        uint64_t *stk = _mul_s_allocate(stkal, toom55_n_itch(n));
        return toom55_mul_s(dst, src0, n, src1, n, stk);
    }

    return fft_mul(dst, src0, n, src1, n);
}

void _sqr_impl(uint64_t *WJR_RESTRICT dst, const uint64_t *src, size_t n) noexcept {
    WJR_ASSERT_ASSUME(n >= 1);
    WJR_ASSERT_L2(WJR_IS_SEPARATE_P(dst, n * 2, src, n));

    if (n < toom2_sqr_threshold) {
        return basecase_sqr(dst, src, n);
    }

    unique_stack_allocator stkal;

    if (n < toom3_sqr_threshold) {
        uint64_t *stk = stkal.allocate<uint64_t>(toom2_sqr_itch(n));
        return toom2_sqr(dst, src, n, stk);
    }

    if (n < toom4_sqr_threshold) {
        uint64_t *stk = _mul_s_allocate(stkal, toom33_n_itch(n));
        return toom3_sqr(dst, src, n, stk);
    }

    if (n < toom5_sqr_threshold) {
        uint64_t *stk = _mul_s_allocate(stkal, toom44_n_itch(n));
        return toom4_sqr(dst, src, n, stk);
    }

    if (n < WJR_SQR_FFT_THRESHOLD) {
        uint64_t *stk = _mul_s_allocate(stkal, toom55_n_itch(n));
        return toom5_sqr(dst, src, n, stk);
    }

    return fft_mul(dst, src, n, src, n);
}

void toom22_mul_s(uint64_t *WJR_RESTRICT dst, const uint64_t *src0, size_t n, const uint64_t *src1,
                  size_t m, uint64_t *stk) noexcept {
    // [u0(l), u1(rn)] (n)
    // [v0(l), v1(rm)] (m)

    // (u0 - u1) * (v0 - v1)

    WJR_ASSERT(m <= n && n < 2 * m);

    const size_t l = (n + 1) / 2;
    const size_t rn = n - l;
    const size_t rm = m - l;

    WJR_ASSERT_ASSUME(0 < rn && rn <= l);
    WJR_ASSERT_ASSUME(0 < rm && rm <= l);
    WJR_ASSERT_ASSUME(rn + rm >= l);
    WJR_ASSERT_ASSUME(l - rn <= 1);

    const auto *const u0 = src0;
    const auto *const u1 = src0 + l;

    const auto *const v0 = src1;
    const auto *const v1 = src1 + l;

    auto *const p0 = dst;
    auto *const p1 = dst + l;
    auto *const p2 = dst + l * 2;
    auto *const p3 = dst + l * 3;

    auto *const wp = stk;
    stk += l * 2;

    bool f = false;

    do {
        if (const ssize_t p = abs_subc_s1(p0, u0, l, u1, rn); p < 0) {
            f ^= 1;
        } else if (WJR_UNLIKELY(p == 0)) {
            goto ZERO;
        }

        if (const ssize_t p = abs_subc_s(p1, v0, l, v1, rm); p < 0) {
            f ^= 1;
        } else if (WJR_UNLIKELY(p == 0)) {
            goto ZERO;
        }

        _inline_mul_n_impl(wp, p0, p1, l, stk);
        break;
    ZERO:
        set_n(wp, 0, l * 2);
        break;
    } while (0);

    _inline_mul_n_impl(p0, u0, v0, l, stk);
    _toom22_mul_s_impl(p2, u1, rn, v1, rm, stk);

    uint64_t cf = 0, cf2 = 0;

    cf = addc_n(p2, p1, p2, l);
    cf2 = cf + addc_n(p1, p0, p2, l);
    cf += addc_sz(p2, p2, l, p3, rn + rm - l);

    if (!f) {
        cf -= subc_n(p1, p1, wp, l * 2);
    } else {
        cf += addc_n(p1, p1, wp, l * 2);
    }

    cf2 = addc_1(p2, p2, l, cf2);
    if (WJR_LIKELY(rn + rm != l)) {
        cf = addc_1(p3, p3, rn + rm - l, cf, cf2);
    }
    WJR_ASSERT(cf == 0);
}

void toom2_sqr(uint64_t *WJR_RESTRICT dst, const uint64_t *src, size_t n, uint64_t *stk) noexcept {
    const size_t l = (n + 1) / 2;
    const size_t rn = n - l;

    WJR_ASSERT_ASSUME(0 < rn && rn <= l);
    WJR_ASSERT_ASSUME(rn * 2 >= l);

    const auto *const u0 = src;
    const auto *const u1 = src + l;

    auto *const p0 = dst;
    auto *const p1 = dst + l;
    auto *const p2 = dst + l * 2;
    auto *const p3 = dst + l * 3;

    auto *const wp = stk;
    stk += l * 2;

    do {
        if (const ssize_t p = abs_subc_s1(p0, u0, l, u1, rn); WJR_UNLIKELY(p == 0)) {
            goto ZERO;
        }

        _inline_sqr_impl(wp, p0, l, stk);
        break;
    ZERO:
        set_n(wp, 0, l * 2);
        break;
    } while (0);

    _inline_sqr_impl(p0, u0, l, stk);
    _inline_sqr_impl(p2, u1, rn, stk);

    uint64_t cf = 0, cf2 = 0;

    cf = addc_n(p2, p1, p2, l);
    cf2 = cf + addc_n(p1, p0, p2, l);
    cf += addc_sz(p2, p2, l, p3, rn * 2 - l);

    cf -= subc_n(p1, p1, wp, l * 2);

    cf2 = addc_1(p2, p2, l, cf2);
    if (WJR_LIKELY(rn * 2 != l)) {
        cf = addc_1(p3, p3, rn * 2 - l, cf, cf2);
    }
    WJR_ASSERT(cf == 0);
}

void toom32_mul_s(uint64_t *WJR_RESTRICT dst, const uint64_t *src0, size_t n, const uint64_t *src1,
                  size_t m, uint64_t *stk) noexcept {
    WJR_ASSERT(m + 2 <= n && n + 8 <= 3 * m);

    const size_t l = (2 * n >= 3 * m ? (n + 2) / 3 : (m + 1) / 2);
    const size_t rn = n - l * 2;
    const size_t rm = m - l;

    WJR_ASSERT_ASSUME(0 < rn && rn <= l);
    WJR_ASSERT_ASSUME(0 < rm && rm <= l);
    WJR_ASSERT_ASSUME(rn + rm >= l);

    const auto *const u0p = src0;
    const auto *const u1p = src0 + l;
    const auto *const u2p = src0 + l * 2;

    const auto *const v0p = src1;
    const auto *const v1p = src1 + l;

    auto *const w0p = dst;
    auto *const w1p = stk;
    auto *const w2p = w1p + l * 2;
    auto *const w3p = dst + l * 3;

    stk += l * 4;

    uint64_t cf = 0;
    uint64_t cf0 = 0, cf1 = 0, cf2 = 0, cf3 = 0;
    bool neg0 = false, neg3 = false;

    // W0 = U0 + U2 : (non-negative)
    cf0 = addc_s(w0p, u0p, l, u2p, rn);

    // W3 = V0 + V1 : (non-negative) v(1)
    cf3 = addc_s(w3p, v0p, l, v1p, rm);
    WJR_ASSERT(cf3 <= 1);

    // W2 = W0 + U1 : (non-negative) u(1)
    cf2 = cf0 + addc_n(w2p, w0p, u1p, l);
    WJR_ASSERT(cf2 <= 2);

    // W1 = W2 * W3 : (non-negative) f(1) = r1
    _mul_n<2, 1>(w1p, w2p, w3p, l, stk, cf1, cf2, cf3);

    // W0 = W0 - U1 : u(-1)
    neg0 = abs_subc_n(w0p, w0p, u1p, l, cf0, cf0, 0) < 0;
    WJR_ASSERT(cf0 <= 1);

    // W3 = V0 - V1 : v(-1)
    neg3 = abs_subc_s(w3p, v0p, l, v1p, rm) < 0;

    // W2 = W0 * W3 : f(-1) = r2
    neg0 ^= neg3;
    _mul_n<1, 0>(w2p, w0p, w3p, l, stk, cf2, cf0, 0);

    // W0 = U0 * V0 : (non-negative) f(0) = r0
    _mul_n(w0p, u0p, v0p, l, stk);

    // W3 = U2 * V1 : (non-negative) f(inf) = r3
    if (rn >= rm) {
        mul_s(w3p, u2p, rn, v1p, rm);
    } else {
        mul_s(w3p, v1p, rm, u2p, rn);
    }

    // W1 = (W1 - W2) >> 1 : (non-negative) (f(1) - f(-1)) / 2
    {
        if (!neg0) {
            cf1 = cf1 - cf2 - subc_n(w1p, w1p, w2p, l * 2);
        } else {
            cf1 = cf1 + cf2 + addc_n(w1p, w1p, w2p, l * 2);
        }

        rshift_n(w1p, w1p, l * 2, 1, cf1);
        cf1 >>= 1;
    }

    // W2 = W1 + f(-1) = r0 + r2
    {
        if (!neg0) {
            cf2 = cf1 + cf2 + addc_n(w2p, w1p, w2p, l * 2);
        } else {
            cf2 = cf1 - cf2 - subc_n(w2p, w1p, w2p, l * 2);
        }
    }

    // Write A = f(0), D = f(inf) in base B = 2^(64*l). A_hi - D_lo
    // occurs with opposite signs at B and B^3. For t = A_hi - D_lo + borrow*B,
    // subtract A_lo + t*B from r0+r2 and restore borrow at B^4.
    // Subtract D_hi + borrow from the high half of r1+r3 before adding t.
    const size_t tail = rn + rm - l;
    const uint64_t borrow = subc_n(dst + l, dst + l, w3p, l);
    cf2 += borrow - subc_n(dst + 2 * l, w2p, dst, 2 * l);
    cf1 -= subc_sz(w1p + l, w1p + l, l, w3p + l, tail, borrow);
    cf1 += addc_n(dst + l, dst + l, w1p, 2 * l);
    cf2 += addc_1(w3p, w3p, l, cf1);
    cf = tail ? addc_1(w3p + l, w3p + l, tail, cf2) : cf2;
    WJR_ASSERT(cf == 0);
}
} // namespace wjr