/**
 * @file text_writer.hpp
 * @brief Bounded text output into caller-owned storage.
 */

#ifndef WJR_TEXT_WRITER_HPP_INCLUDED
#define WJR_TEXT_WRITER_HPP_INCLUDED

#include <concepts>
#include <cstddef>
#include <span>
#include <string_view>
#include <utility>

namespace wjr {

namespace detail {
struct integer_appender;
} // namespace detail

/**
 * @brief Append text without allocating or writing a terminator.
 * @pre The buffer must remain valid while using the writer or its returned views.
 * @details Each operation commits its entire result or returns false. A failed
 * operation preserves size() and the written prefix. The unused tail may change
 * after a failed callback. Failure is not sticky.
 */
class text_writer {
public:
    constexpr explicit text_writer(std::span<char> buffer) noexcept : m_buffer(buffer) {}

    text_writer(const text_writer &) = delete;
    text_writer &operator=(const text_writer &) = delete;

    [[nodiscard]] constexpr std::size_t size() const noexcept { return m_size; }
    [[nodiscard]] constexpr std::size_t remaining() const noexcept {
        return m_buffer.size() - m_size;
    }

    /// @brief Borrow the current prefix. The returned length does not track later writes.
    [[nodiscard]] constexpr std::string_view written() const noexcept {
        return {m_buffer.data(), m_size};
    }

    /// @brief Append one character in constant time.
    [[nodiscard]] constexpr bool try_push_back(char ch) noexcept {
        if (remaining() == 0)
            return false;
        m_buffer[m_size++] = ch;
        return true;
    }

    /// @brief Append the entire view in linear time. Overlapping input is supported.
    [[nodiscard]] constexpr bool try_append(std::string_view text) noexcept {
        if (text.size() > remaining())
            return false;
        if (!text.empty()) {
            std::char_traits<char>::move(m_buffer.data() + m_size, text.data(), text.size());
            m_size += text.size();
        }
        return true;
    }

    /**
     * @brief Let a producer fill the unused suffix and return its byte count.
     * @pre The producer writes only within the supplied span, does not reenter this
     * writer and initializes every byte it commits. It must not retain the span.
     * @return False if the returned count exceeds the available space.
     * @details Invokes the producer once, including on an empty span. Returning
     * std::string_view::npos indicates failure. Exceptions propagate without
     * advancing the cursor. The writer adds constant overhead.
     */
    template <typename F>
    requires requires(F &&fn) {
        { std::forward<F>(fn)(std::span<char>{}) } -> std::same_as<std::size_t>;
    }
    [[nodiscard]] constexpr bool
    try_append_with(F &&produce) noexcept(noexcept(std::forward<F>(produce)(std::span<char>{}))) {
        const auto count = std::forward<F>(produce)(m_buffer.subspan(m_size));
        if (count == std::string_view::npos || count > remaining())
            return false;
        m_size += count;
        return true;
    }

private:
    friend struct detail::integer_appender;
    std::span<char> m_buffer;
    std::size_t m_size = 0;
};

} // namespace wjr

#endif // WJR_TEXT_WRITER_HPP_INCLUDED
