/**
 * @file string_view.hpp
 * @brief Non-owning operations on C++20 string views.
 */

#ifndef WJR_STRING_VIEW_HPP_INCLUDED
#define WJR_STRING_VIEW_HPP_INCLUDED

#include <optional>
#include <string_view>
#include <type_traits>
#include <utility>

namespace wjr {

template <typename CharT, typename Traits>
constexpr bool starts_with(std::basic_string_view<CharT, Traits> str,
                           std::basic_string_view<CharT, Traits> sv) noexcept {
    return str.starts_with(sv);
}

template <typename CharT, typename Traits>
constexpr bool ends_with(std::basic_string_view<CharT, Traits> str,
                         std::basic_string_view<CharT, Traits> sv) noexcept {
    return str.ends_with(sv);
}

/// @brief Remove a matching prefix. An empty prefix succeeds without advancing.
/// @return True on a match. Otherwise the address and size of input are unchanged.
/// @details At most prefix.size() character comparisons. No allocation.
template <typename CharT, typename Traits>
[[nodiscard]] constexpr bool
consume_prefix(std::basic_string_view<CharT, Traits> &input,
               std::type_identity_t<std::basic_string_view<CharT, Traits>> prefix) noexcept {
    if (input.starts_with(prefix)) [[likely]] {
        input.remove_prefix(prefix.size());
        return true;
    }
    return false;
}

/// @brief Remove a matching suffix. An empty suffix succeeds without advancing.
/// @return True on a match. Otherwise the address and size of input are unchanged.
/// @details At most suffix.size() character comparisons. No allocation.
template <typename CharT, typename Traits>
[[nodiscard]] constexpr bool
consume_suffix(std::basic_string_view<CharT, Traits> &input,
               std::type_identity_t<std::basic_string_view<CharT, Traits>> suffix) noexcept {
    if (input.ends_with(suffix)) [[likely]] {
        input.remove_suffix(suffix.size());
        return true;
    }
    return false;
}

/// @brief Split at the first separator, preserving empty fields. Both views borrow input.
/// @return std::nullopt when the separator is absent.
/// @details Linear in input.size(), with constant extra space and no allocation.
/// The input storage must remain valid while either returned field is used.
template <typename CharT, typename Traits>
[[nodiscard]] constexpr auto split_once(std::basic_string_view<CharT, Traits> input,
                                        std::type_identity_t<CharT> separator) noexcept
    -> std::optional<
        std::pair<std::basic_string_view<CharT, Traits>, std::basic_string_view<CharT, Traits>>> {
    const auto pos = input.find(separator);
    if (pos == input.npos)
        return std::nullopt;
    using view = std::basic_string_view<CharT, Traits>;
    return std::pair{view(input.data(), pos), view(input.data() + pos + 1, input.size() - pos - 1)};
}

} // namespace wjr

#endif // WJR_STRING_VIEW_HPP_INCLUDED
