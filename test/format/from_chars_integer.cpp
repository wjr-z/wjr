#include <wjr/format/charconv.hpp>

#include <array>
#include <charconv>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

#include <gtest/gtest.h>

namespace {

template <typename T, typename Base>
void check_number(std::string_view text, Base base) {
    const char *first = text.data();
    const char *last = first + text.size();
    T expected = 42;
    T actual = 42;
    const auto reference = std::from_chars(first, last, expected, static_cast<int>(base));
    const auto result = wjr::from_chars(first, last, actual, base);
    ASSERT_EQ(result.ec, reference.ec);
    ASSERT_EQ(result.ptr, reference.ptr);
    ASSERT_EQ(actual, expected);
}

TEST(from_chars_integer, rejects_non_digits_and_unmatched_signs) {
    for (auto text : {"", "-", "-x", "-!", "+1", " 1", "a", "12:", "00A", "-2147483648",
                      "2147483648!", "-2147483649!", "-9223372036854775808", "-0x"}) {
        check_number<int32_t>(text, wjr::integral_constant<unsigned, 10>{});
        check_number<int64_t>(text, 10);
        check_number<int64_t>(text, 2);
    }
}

TEST(from_chars_integer, decimal_blocks_stop_at_each_invalid_byte) {
    // Include complete blocks after overflow and a partial final block.
    constexpr std::string_view digits = "12345678901234567890123456789012345678901234567";
    for (int byte = 0; byte < 256; ++byte) {
        for (std::size_t pos = 0; pos < digits.size(); ++pos) {
            std::string text(digits);
            text[pos] = static_cast<char>(byte);
            check_number<uint64_t>(text, wjr::integral_constant<unsigned, 10>{});
            check_number<uint32_t>(text, 10);
            if (HasFatalFailure())
                return;
        }
    }
}

TEST(from_chars_integer, binary_blocks_preserve_digit_order_and_count_significant_bits) {
    for (unsigned pattern = 0; pattern < 256; ++pattern) {
        std::string text(72, '0');
        for (unsigned i = 0; i < 8; ++i)
            text[8 + i] = text[64 + i] = static_cast<char>('0' + ((pattern >> i) & 1));
        check_number<uint64_t>(text, wjr::integral_constant<unsigned, 2>{});
        check_number<int64_t>(text, 2);
        check_number<uint8_t>(text.substr(8, 8), 2);
        check_number<uint64_t>("1" + text, 2);
        for (unsigned pos = 0; pos < 16; ++pos) {
            std::string with_stop = "10101010101010101";
            with_stop[pos] = static_cast<char>(pattern);
            check_number<uint32_t>(with_stop, 2);
        }
        if (HasFatalFailure())
            return;
    }
}

TEST(from_chars_integer, decimal_zero_blocks_preserve_the_first_unmatched_byte) {
    for (unsigned length = 0; length <= 80; ++length) {
        const std::string zeros(length, '0');
        for (const char *suffix :
             {"", "!", "7.", "18446744073709551615;", "18446744073709551616!"}) {
            const auto text = zeros + suffix;
            check_number<uint64_t>(text, wjr::integral_constant<unsigned, 10>{});
            check_number<uint32_t>(text, 10);
            check_number<int64_t>("-" + text, 10);
        }

        // The zero-block shortcut is only valid before any significant digit.
        check_number<uint64_t>("1" + zeros + "9!", 10);

        std::string bytes(length, '\0');
        bytes.push_back(7);
        bytes.push_back(10);
        uint64_t value = 42;
        const auto result =
            wjr::from_chars(bytes.data(), bytes.data() + bytes.size(), value,
                            wjr::integral_constant<unsigned, 10>{}, wjr::origin_converter);
        ASSERT_EQ(result.ec, std::errc{});
        EXPECT_EQ(result.ptr, bytes.data() + length + 1);
        EXPECT_EQ(value, 7);
    }
}

template <typename T>
void check_limits() {
    for (unsigned base = 2; base <= 36; ++base) {
        SCOPED_TRACE(base);
        for (auto value : {std::numeric_limits<T>::min(), T(1), std::numeric_limits<T>::max()}) {
            char buffer[70];
            auto result = std::to_chars(buffer, buffer + sizeof(buffer), value, base);
            ASSERT_EQ(result.ec, std::errc{});
            std::string text(buffer, result.ptr);
            check_number<T>(text, base);
            text.insert(text.front() == '-' ? 1 : 0, 40, '0');
            check_number<T>(text + "!", base);
            check_number<T>(text + "100000000000000000000000000000000000000!", base);
        }
        check_number<T>("0xff", base);
        check_number<T>("aBcDeFgHiJkLmNoPqRsTuVwXyZ.", base);
    }
}

TEST(from_chars_integer, full_base_range_and_overflow_consumption) {
    check_limits<int8_t>();
    check_limits<uint8_t>();
    check_limits<int16_t>();
    check_limits<uint16_t>();
    check_limits<int32_t>();
    check_limits<uint32_t>();
    check_limits<int64_t>();
    check_limits<uint64_t>();
    check_number<long>("7fF;", wjr::integral_constant<unsigned, 16>{});
    check_number<unsigned long>("ZzZ_", wjr::integral_constant<unsigned, 36>{});
    check_number<int64_t>("-1000000000000000000000000000000000000000000000000000000000000000",
                          wjr::integral_constant<unsigned, 2>{});
}

TEST(from_chars_integer, raw_digits_use_values_without_ascii_conversion) {
    for (unsigned base = 2; base <= 36; ++base) {
        std::array<char, 40> raw{};
        raw[19] = static_cast<char>(base - 1);
        raw[20] = 1;
        raw[21] = static_cast<char>(base);
        uint64_t value = 42;
        auto result = wjr::from_chars(raw.data(), raw.data() + raw.size(), value, base,
                                      wjr::origin_converter);
        ASSERT_EQ(result.ec, std::errc{});
        EXPECT_EQ(result.ptr, raw.data() + 21);
        EXPECT_EQ(value, (base - 1) * base + 1);
        raw.fill(static_cast<char>(base - 1));
        uint8_t small = 42;
        const auto overflow = wjr::from_chars(raw.data(), raw.data() + raw.size(), small, base,
                                              wjr::origin_converter);
        EXPECT_EQ(overflow.ptr, raw.data() + raw.size());
        EXPECT_EQ(overflow.ec, std::errc::result_out_of_range);
        EXPECT_EQ(small, 42);
    }
}

TEST(from_chars_integer, rejects_invalid_base_before_narrowing) {
    constexpr std::string_view input = "101";
    for (int64_t base : std::array<int64_t, 5>{-2, 0, 1, 37, (int64_t{1} << 32) + 10}) {
        int value = 42;
        auto result = wjr::from_chars(input.data(), input.data() + input.size(), value, base);
        EXPECT_EQ(result.ptr, input.data());
        EXPECT_EQ(result.ec, std::errc::invalid_argument);
        EXPECT_EQ(value, 42);
    }
}

} // namespace
