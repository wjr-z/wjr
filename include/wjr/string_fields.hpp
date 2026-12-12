/**
 * @file string_fields.hpp
 * @brief Borrowed fields for delimited text.
 */

#ifndef WJR_STRING_FIELDS_HPP_INCLUDED
#define WJR_STRING_FIELDS_HPP_INCLUDED

#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <ranges>
#include <string_view>
#include <type_traits>

#include <wjr/config/attribute.hpp>
#include <wjr/format/ctype.hpp>
#if WJR_HAS_SIMD(SSE2)
    #include <emmintrin.h>
#endif

namespace wjr {

/**
 * @brief Split a string view on a single character, including every empty field.
 * @details A forward, borrowed range of string views. Empty input gives one empty
 * field. Construction finds the first delimiter so begin() is constant time.
 * One traversal takes linear time and constant auxiliary space.
 * @pre The character storage must remain valid and unchanged during traversal.
 */
template <typename CharT, typename Traits = std::char_traits<CharT>>
class split_view : public std::ranges::view_interface<split_view<CharT, Traits>> {
    using view_type = std::basic_string_view<CharT, Traits>;

public:
    class iterator {
    public:
        using value_type = view_type;
        using difference_type = std::ptrdiff_t;
        using iterator_concept = std::forward_iterator_tag;
        using iterator_category = std::input_iterator_tag;

        constexpr iterator() noexcept = default;

        [[nodiscard]] constexpr value_type operator*() const noexcept {
            return {m_first, static_cast<std::size_t>(m_next - m_first)};
        }

        WJR_INTRINSIC_CONSTEXPR iterator &operator++() noexcept {
            if (m_next == m_end) {
                m_done = true;
            } else {
                m_first = m_next + 1;
                _find_end();
            }
            return *this;
        }

        constexpr iterator operator++(int) noexcept {
            auto old = *this;
            ++*this;
            return old;
        }

        friend constexpr bool operator==(const iterator &it, std::default_sentinel_t) noexcept {
            return it.m_done;
        }

        friend constexpr bool operator==(const iterator &a, const iterator &b) noexcept {
            return a.m_done == b.m_done && (a.m_done || a.m_first == b.m_first);
        }

    private:
        friend class split_view;

        WJR_INTRINSIC_CONSTEXPR iterator(view_type input, CharT separator) noexcept
            : m_first(input.data()), m_end(input.data() + input.size()), m_scan(input.data()),
              m_separator(separator), m_done(false) {
            _find_end();
        }

        WJR_INTRINSIC_CONSTEXPR void _find_end() noexcept {
#if WJR_HAS_SIMD(SSE2)
            if constexpr (std::same_as<view_type, std::string_view>) {
                if (!std::is_constant_evaluated()) {
                    _scan_bytes();
                    return;
                }
            }
#endif
            const view_type rest(m_first, static_cast<std::size_t>(m_end - m_first));
            const auto pos = rest.find(m_separator);
            m_next = pos == view_type::npos ? m_end : m_first + pos;
        }

#if WJR_HAS_SIMD(SSE2)
        WJR_INTRINSIC_INLINE void _scan_bytes() noexcept
        requires std::same_as<view_type, std::string_view>
        {
            // The mask describes the 32 bytes immediately preceding m_scan.
            while (m_pending == 0) {
                if (m_end - m_scan < 32) {
                    while (m_scan != m_end && *m_scan != m_separator)
                        ++m_scan;
                    m_next = m_scan;
                    if (m_scan != m_end)
                        ++m_scan;
                    return;
                }
                const auto separator = _mm_set1_epi8(m_separator);
                __m128i lo, hi;
                std::memcpy(&lo, m_scan, sizeof(lo));
                std::memcpy(&hi, m_scan + 16, sizeof(hi));
                m_scan += 32;
                const auto a =
                    static_cast<unsigned>(_mm_movemask_epi8(_mm_cmpeq_epi8(lo, separator)));
                const auto b =
                    static_cast<unsigned>(_mm_movemask_epi8(_mm_cmpeq_epi8(hi, separator)));
                m_pending = a | (b << 16);
            }
            m_next = m_scan - 32 + std::countr_zero(m_pending);
            m_pending &= m_pending - 1;
        }
#endif

        const CharT *m_first = nullptr;
        const CharT *m_next = nullptr;
        const CharT *m_end = nullptr;
        const CharT *m_scan = nullptr;
        unsigned m_pending = 0;
        CharT m_separator{};
        bool m_done = true;
    };

    /// @brief Accept only an explicit view so an owning temporary cannot bind accidentally.
    template <typename View>
    requires std::same_as<View, view_type>
    WJR_INTRINSIC_CONSTEXPR explicit split_view(View input, CharT separator) noexcept
        : m_begin(input, separator) {}

    [[nodiscard]] constexpr iterator begin() const noexcept { return m_begin; }
    [[nodiscard]] constexpr std::default_sentinel_t end() const noexcept { return {}; }

private:
    iterator m_begin;
};

template <typename CharT, typename Traits>
split_view(std::basic_string_view<CharT, Traits>,
           std::type_identity_t<CharT>) -> split_view<CharT, Traits>;

/// @brief Remove ASCII space and tab through carriage return from both ends.
/// @details Returns a borrowed subview. Scans only the edges, independent of locale.
template <typename View>
requires std::same_as<View, std::string_view>
[[nodiscard]] WJR_INTRINSIC_CONSTEXPR std::string_view trim_ascii(View text) noexcept {
    const char *first = text.data();
    const char *last = first + text.size();
    while (first != last && wjr::isSpace(*first))
        ++first;
    while (first != last && wjr::isSpace(last[-1]))
        --last;
    return {first, static_cast<std::size_t>(last - first)};
}

} // namespace wjr

template <typename CharT, typename Traits>
inline constexpr bool std::ranges::enable_borrowed_range<wjr::split_view<CharT, Traits>> = true;

#endif // WJR_STRING_FIELDS_HPP_INCLUDED
