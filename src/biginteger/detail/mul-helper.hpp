#include <bit>

#include <wjr/biginteger/detail/mul.hpp>

namespace wjr {

namespace {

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

// Other Toom kernels pass a cursor past their interpolation buffers. Only this
// distinct type denotes writable storage for a balanced Karatsuba child.
struct karatsuba_scratch {
    uint64_t *data;
};

template <size_t Threshold, size_t Next>
karatsuba_scratch child_scratch(unique_stack_allocator &arena, size_t n) noexcept {
    if (n < Threshold || n >= Next) {
        return {nullptr};
    }
    return {arena.allocate<uint64_t>(toom2_itch<Threshold, Next>(n))};
}

} // namespace

template <uint64_t maxn = UINT64_MAX>
WJR_INTRINSIC_INLINE uint64_t try_addmul_1(WJR_MAYBE_UNUSED uint64_t *dst,
                                           WJR_MAYBE_UNUSED const uint64_t *src, size_t n,
                                           uint64_t ml) noexcept {
    WJR_ASSERT_ASSUME(n >= 1);
    WJR_ASSERT_L2(WJR_IS_SAME_OR_INCR_P(dst, n, src, n));

    WJR_ASSERT_ASSUME(ml <= maxn);

    if constexpr (maxn == 0) {
        return 0;
    } else {
        if constexpr (maxn <= 3) {
            if (ml == 0) {
                return 0;
            }

            if constexpr (maxn == 1) {
                return addc_n(dst, dst, src, n);
            } else {
                if (ml == 1) {
                    return addc_n(dst, dst, src, n);
                }

                if constexpr (maxn == 2) {
                    return addlsh_n(dst, dst, src, n, 1);
                } else {
                    if (ml == 2) {
                        return addlsh_n(dst, dst, src, n, 1);
                    }

                    return addmul_1(dst, src, n, ml);
                }
            }
        } else {
            if (WJR_UNLIKELY(ml <= 2)) {
                switch (ml) {
                case 0: {
                    return 0;
                }
                case 1: {
                    return addc_n(dst, dst, src, n);
                }
                default: {
                    return addlsh_n(dst, dst, src, n, 1);
                }
                }
            }

            return addmul_1(dst, src, n, ml);
        }
    }
}

WJR_INTRINSIC_INLINE void _mul_n(uint64_t *WJR_RESTRICT dst, const uint64_t *src0,
                                 const uint64_t *src1, size_t n,
                                 WJR_MAYBE_UNUSED uint64_t *stk) noexcept {
    mul_n(dst, src0, src1, n);
}

WJR_INTRINSIC_INLINE void _mul_n(uint64_t *WJR_RESTRICT dst, const uint64_t *src0,
                                 const uint64_t *src1, size_t n, karatsuba_scratch work) noexcept {
    if (work.data) {
        return toom22_mul_s(dst, src0, n, src1, n, work.data);
    }
    mul_n(dst, src0, src1, n);
}

template <uint64_t m0 = UINT64_MAX, uint64_t m1 = UINT64_MAX, typename Scratch>
WJR_INTRINSIC_INLINE void _mul_n(uint64_t *WJR_RESTRICT dst, const uint64_t *src0,
                                 const uint64_t *src1, size_t n, Scratch stk, uint64_t &c_out,
                                 uint64_t cf0, uint64_t cf1) noexcept {
    WJR_ASSERT_ASSUME(cf0 <= m0);
    WJR_ASSERT_ASSUME(cf1 <= m1);

    _mul_n(dst, src0, src1, n, stk);

    if constexpr (m0 == 0 || m1 == 0) {
        c_out = 0;
    } else if constexpr (m0 == 1 || m1 == 1) {
        if constexpr (m0 == 1 && m1 == 1) {
            c_out = cf0 && cf1;
        } else if constexpr (m0 == 1) {
            c_out = cf0 ? cf1 : 0;
        } else {
            c_out = cf1 ? cf0 : 0;
        }
    } else {
        c_out = cf0 * cf1;
    }

    c_out += try_addmul_1<m0>(dst + n, src1, n, cf0);
    c_out += try_addmul_1<m1>(dst + n, src0, n, cf1);
}

} // namespace wjr
