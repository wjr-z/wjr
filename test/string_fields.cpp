#include <wjr/string_fields.hpp>

#include <algorithm>
#include <array>
#include <string>

#include <gtest/gtest.h>

namespace {

using namespace std::string_view_literals;
using fields = wjr::split_view<char>;
static_assert(std::ranges::view<fields>);
static_assert(std::ranges::forward_range<const fields>);
static_assert(std::ranges::borrowed_range<fields>);
static_assert(std::same_as<std::ranges::range_value_t<fields>, std::string_view>);
static_assert(!std::is_constructible_v<fields, std::string, char>);

constexpr bool borrow_iterator() {
    auto it = std::ranges::begin(wjr::split_view("1,,3,"sv, ','));
    auto copy = it;
    if (*it++ != "1" || *copy != "1" || it == copy || *it++ != "" || *it++ != "3" || *it++ != "")
        return false;
    return it == std::default_sentinel && ++copy != it && *copy == "";
}
static_assert(borrow_iterator());

constexpr bool constant_multiblock() {
    const auto input = "0123456789012345678901234567890,,abcdefghijklmnopqrstuvwxyz012345,tail"sv;
    const auto parts = wjr::split_view(input, ',');
    return std::ranges::equal(
        parts, std::array{input.substr(0, 31), ""sv, input.substr(33, 32), "tail"sv});
}
static_assert(constant_multiblock());
static_assert(wjr::trim_ascii("\v a\t b\n "sv) == "a\t b");

TEST(string_fields, empty_and_embedded_zero) {
    const fields empty(std::string_view{}, ',');
    EXPECT_EQ(std::ranges::distance(empty), 1);
    EXPECT_TRUE((*empty.begin()).empty());
    EXPECT_TRUE(std::ranges::equal(wjr::split_view("\0a\0b\0"sv, '\0'),
                                   std::array{""sv, "a"sv, "b"sv, ""sv}));
    EXPECT_TRUE(
        std::ranges::equal(wjr::split_view(L"a::b"sv, L':'), std::array{L"a"sv, L""sv, L"b"sv}));
}

void check_fields(std::string_view text, char separator) {
    const auto parts = wjr::split_view(text, separator);
    std::size_t offset = 0;
    auto it = parts.begin();
    for (;;) {
        const auto pos = text.find(separator, offset);
        const auto length = (pos == text.npos ? text.size() : pos) - offset;
        ASSERT_NE(it, parts.end());
        const auto field = *it++;
        ASSERT_EQ(field.data(), text.data() + offset);
        ASSERT_EQ(field, text.substr(offset, length));
        if (pos == text.npos)
            break;
        offset = pos + 1;
    }
    EXPECT_EQ(it, parts.end());
}

TEST(string_fields, each_half_block_mask_and_unaligned_tail) {
    std::array<char, 65> data;
    data.fill('a');
    for (unsigned mask = 0; mask < 65536; ++mask) {
        for (unsigned i = 0; i < 16; ++i) {
            data[1 + i] = (mask & (1u << i)) ? ',' : 'x';
            data[17 + i] = (mask & (1u << (15 - i))) ? ',' : 'x';
        }
        check_fields({data.data() + 1, 33}, ',');
        if (HasFatalFailure())
            return;
    }
    for (std::size_t length = 0; length <= 64; ++length) {
        for (std::size_t i = 0; i <= length; ++i) {
            data.fill('x');
            if (i < length)
                data[1 + i] = static_cast<char>(0xff);
            check_fields({data.data() + 1, length}, static_cast<char>(0xff));
        }
    }
}

TEST(string_fields, iterator_copies_keep_independent_pending_delimiters) {
    std::array<char, 97> input;
    input.fill(',');
    const auto parts = wjr::split_view(std::string_view(input.data(), input.size()), ',');
    auto first = parts.begin();
    auto second = first;
    for (std::size_t i = 0; i <= input.size(); ++i) {
        ASSERT_NE(first, parts.end());
        EXPECT_EQ((*first).data(), input.data() + i);
        ++first;
    }
    EXPECT_EQ(first, parts.end());
    EXPECT_EQ(second, parts.begin());
    EXPECT_EQ(std::ranges::distance(second, parts.end()), 98);
}

struct equal_delimiters : std::char_traits<char> {
    static constexpr bool eq(char a, char b) noexcept {
        return (a == ';' ? ',' : a) == (b == ';' ? ',' : b);
    }
    static constexpr const char *find(const char *s, std::size_t count, char ch) noexcept {
        for (std::size_t i = 0; i < count; ++i)
            if (eq(s[i], ch))
                return s + i;
        return nullptr;
    }
};

TEST(string_fields, custom_find_controls_splitting) {
    using view = std::basic_string_view<char, equal_delimiters>;
    const auto range = wjr::split_view(view("a;b,c;longer_than_a_full_thirty_two_byte_block"), ',');
    static_assert(std::same_as<std::ranges::range_value_t<decltype(range)>, view>);
    EXPECT_EQ(std::ranges::distance(range), 4);
}

TEST(string_fields, trim_is_ascii_only) {
    EXPECT_EQ(wjr::trim_ascii(std::string_view{}).data(), nullptr);
    EXPECT_TRUE(wjr::trim_ascii(" \n\t\v\f\r"sv).empty());
    for (int i = 0; i < 256; ++i) {
        const char c = static_cast<char>(i);
        const char input[] = {c, 'a', c};
        const auto result = wjr::trim_ascii(std::string_view(input, 3));
        const bool space = i == 32 || (i >= 9 && i <= 13);
        EXPECT_EQ(result.size(), space ? 1u : 3u);
        EXPECT_EQ(result.data(), input + (space ? 1 : 0));
    }
}

} // namespace
