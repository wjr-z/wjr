#ifndef WJR_JSON_LEXER_IMPL_HPP__
#define WJR_JSON_LEXER_IMPL_HPP__

#include <wjr/crtp/class_base.hpp>
#include <wjr/math/bit.hpp>
#include <wjr/span.hpp>

namespace wjr::json {

namespace lexer_detail {

WJR_CONST WJR_INLINE_CONSTEXPR uint64_t calc_backslash(uint64_t B) noexcept {
    uint64_t maybe_escaped = B << 1;

    uint64_t maybe_escaped_and_odd_bits = maybe_escaped | 0xAAAAAAAAAAAAAAAAULL;
    uint64_t even_series_codes_and_odd_bits = maybe_escaped_and_odd_bits - B;

    return even_series_codes_and_odd_bits ^ 0xAAAAAAAAAAAAAAAAULL;
}

// Each group starts with a real token. Its last three lanes may be padding.
// Leave the fourth bit for the caller to clear if another token follows.
WJR_INTRINSIC_INLINE uint64_t write_token_group(uint32_t *out, uint32_t base,
                                                uint64_t mask) noexcept {
    out[0] = base + wjr::ctz(mask);
    mask = wjr::clear_lowbit(mask);
    out[1] = base + wjr::countr_zero(mask);
    mask = wjr::clear_lowbit(mask);
    out[2] = base + wjr::countr_zero(mask);
    mask = wjr::clear_lowbit(mask);
    out[3] = base + wjr::countr_zero(mask);
    return mask;
}

/// @pre mask != 0 and num == popcount(mask).
WJR_INTRINSIC_INLINE void write_tokens(uint32_t *out, uint32_t base, uint64_t mask,
                                       int num) noexcept {
    WJR_ASSUME(!(base & 0x3f));
    mask = write_token_group(out, base, mask);
    if (WJR_UNLIKELY(num <= 4)) {
        return;
    }
    mask = write_token_group(out + 4, base, wjr::clear_lowbit(mask));
    if (WJR_LIKELY(num <= 8)) {
        return;
    }
    mask = write_token_group(out + 8, base, wjr::clear_lowbit(mask));
    if (WJR_LIKELY(num <= 12)) {
        return;
    }
    mask = write_token_group(out + 12, base, wjr::clear_lowbit(mask));
    if (WJR_LIKELY(num <= 16)) {
        return;
    }
    mask = wjr::clear_lowbit(mask);
    for (int i = 16; i < num; ++i) {
        out[i] = base + wjr::ctz(mask);
        mask = wjr::clear_lowbit(mask);
    }
}

} // namespace lexer_detail

class lexer {
    constexpr static uint32_t big_mask = static_cast<uint32_t>(1) << 31;

public:
    using size_type = uint32_t;

    lexer() = delete;
    lexer(const lexer &) = delete;
    lexer(lexer &&) = default;
    lexer &operator=(const lexer &) = delete;
    lexer &operator=(lexer &&) = default;
    ~lexer() = default;

    constexpr lexer(std::string_view input) noexcept
        : first(input.data()), last(input.data() + input.size()) {}

    /// @brief Read complete 64-byte blocks until the token count exceeds the threshold or input
    /// ends.
    /// @pre token_buf has space for token_buf_size + 64 entries. The threshold excludes this
    /// extra block and must be less than 2^31 - 64. Offsets must be representable by size_type.
    /// @return Number of valid offsets. Ignore any speculative writes beyond this prefix.
    uint32_t read(uint32_t *token_buf, size_type token_buf_size) noexcept;

    constexpr const char *begin() const noexcept { return first; }
    constexpr const char *end() const noexcept { return last; }

private:
    const char *first;
    const char *last;

    uint64_t prev_in_string = 0;
    uint64_t prev_is_escape = 0;
    uint64_t prev_is_ws = ~0ull;
    uint32_t idx = 0;
};

/// @brief Remove whitespace outside strings from [first, last).
/// @pre dst has room for last - first bytes; dst may equal first for in-place minification.
/// @return The end of the written output.
extern WJR_ALL_NONNULL WJR_RETURNS_NONNULL char *minify(char *dst, const char *first,
                                                        const char *last) noexcept;

} // namespace wjr::json

#endif // WJR_JSON_LEXER_IMPL_HPP__