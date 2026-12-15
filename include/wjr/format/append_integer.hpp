/**
 * @file append_integer.hpp
 * @brief Integer formatting for bounded text output.
 */

#ifndef WJR_FORMAT_APPEND_INTEGER_HPP_INCLUDED
#define WJR_FORMAT_APPEND_INTEGER_HPP_INCLUDED

#include <charconv>
#include <concepts>
#include <type_traits>

#include <wjr/format/charconv.hpp>
#include <wjr/text_writer.hpp>

namespace wjr {

namespace detail {

// A successful to_chars already bounds the end pointer. Only this adapter can
// commit it directly. User-supplied producers must pass the count checks.
struct integer_appender {
    template <int Base, typename T>
    static constexpr bool append(text_writer &out, T value) noexcept {
        if (out.remaining() == 0)
            return false;
        auto *const first = out.m_buffer.data() + out.m_size;
        auto *const last = out.m_buffer.data() + out.m_buffer.size();
        const auto commit = [&out](const auto &result) noexcept {
            if (result.ec != std::errc{})
                return false;
            out.m_size = static_cast<std::size_t>(result.ptr - out.m_buffer.data());
            return true;
        };
        // Only these radices have a contiguous WJR digit writer. Unary plus
        // applies integral promotion before converting a narrow integer.
        if constexpr (Base == 2 || Base == 4 || Base == 8 || Base == 10 || Base == 16 ||
                      Base == 32) {
            if (!std::is_constant_evaluated())
                return commit(
                    wjr::to_chars(first, last, +value, integral_constant<unsigned, Base>{}));
        }
        return commit(std::to_chars(first, last, +value, Base));
    }
};

} // namespace detail

/// @brief Append an integer in base 2 through 36 with lowercase digits and no prefix.
/// @return False on insufficient space. The committed prefix is unchanged.
/// @details Linear in the number of digits. Characters are formatted numerically.
/// The unused suffix is unspecified on failure. No intermediate string is created.
template <int Base = 10, std::integral T>
requires(Base >= 2 && Base <= 36 && !std::same_as<std::remove_cv_t<T>, bool> &&
         sizeof(T) <= sizeof(unsigned long long))
[[nodiscard]] constexpr bool try_append_integer(text_writer &out, T value) noexcept {
    return detail::integer_appender::append<Base>(out, value);
}

} // namespace wjr

#endif // WJR_FORMAT_APPEND_INTEGER_HPP_INCLUDED
