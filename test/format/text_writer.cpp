#include <wjr/format/append_integer.hpp>
#include <wjr/text_writer.hpp>

#include <array>
#include <charconv>
#include <cstdint>
#include <limits>
#include <string_view>
#include <type_traits>

#include <gtest/gtest.h>

namespace {

using namespace std::string_view_literals;

template <int Base, typename T>
concept can_write = requires(wjr::text_writer &out, T n) {
    { wjr::try_append_integer<Base>(out, n) } noexcept -> std::same_as<bool>;
};
static_assert(can_write<2, int> && can_write<36, std::uint64_t>);
static_assert(!can_write<1, int> && !can_write<37, int>);
static_assert(!can_write<10, bool> && !can_write<10, float>);
static_assert(!std::is_copy_constructible_v<wjr::text_writer>);

constexpr bool append_text() {
    char buffer[6]{};
    wjr::text_writer out(buffer);
    if (!out.try_append("a\0"sv) || !out.try_push_back('='))
        return false;
    const auto prefix = out.written();
    return !out.try_append("long") && out.try_append(prefix) && out.remaining() == 0 &&
           !out.try_push_back('x') && out.try_append({}) && prefix == "a\0="sv &&
           out.written() == "a\0=a\0="sv;
}
static_assert(append_text());

#if defined(__cpp_lib_constexpr_charconv) && __cpp_lib_constexpr_charconv >= 202207L
static_assert([] {
    char buffer[5]{};
    wjr::text_writer out(buffer);
    return wjr::try_append_integer<16>(out, -255) && out.try_push_back('/') &&
           wjr::try_append_integer<36>(out, 35) && out.written() == "-ff/z"sv;
}());
#endif

static_assert(!noexcept(std::declval<wjr::text_writer &>().try_append_with([](std::span<char>) {
    return std::size_t{0};
})));
static_assert(noexcept(std::declval<wjr::text_writer &>().try_append_with(
    [](std::span<char>) noexcept { return std::size_t{0}; })));

TEST(text_writer, producer_commits_only_valid_counts) {
    char buffer[3]{};
    wjr::text_writer out(buffer);
    ASSERT_TRUE(out.try_append("a"));
    EXPECT_FALSE(out.try_append_with([](std::span<char> dst) {
        dst.front() = '!';
        return dst.size() + 1;
    }));
    EXPECT_EQ(out.written(), "a");
#if !defined(WJR_DISABLE_EXCEPTIONS)
    EXPECT_THROW((void)out.try_append_with([](std::span<char> dst) -> std::size_t {
        dst.front() = '?';
        throw 1;
    }),
                 int);
    EXPECT_EQ(out.written(), "a");
#endif
    ASSERT_TRUE(out.try_append_with([](std::span<char> dst) {
        dst.front() = 'b';
        dst.back() = 'c';
        return dst.size();
    }));
    bool called = false;
    EXPECT_TRUE(out.try_append_with([&](std::span<char> dst) {
        called = dst.empty();
        return dst.size();
    }));
    EXPECT_TRUE(called);
    EXPECT_EQ(out.written(), "abc");
}

TEST(text_writer, empty_and_exact_capacity) {
    wjr::text_writer empty(std::span<char>{});
    EXPECT_TRUE(empty.written().empty());
    EXPECT_EQ(empty.remaining(), 0u);
    EXPECT_TRUE(empty.try_append({}));
    EXPECT_FALSE(empty.try_push_back('x'));
    EXPECT_FALSE(wjr::try_append_integer(empty, 0));
    EXPECT_TRUE(append_text());
}

TEST(text_writer, overlapping_source_in_both_directions) {
    char left[] = "123456";
    wjr::text_writer a(left);
    ASSERT_TRUE(a.try_append({left + 1, 5}));
    EXPECT_EQ(a.written(), "23456");
    char right[] = "123456";
    wjr::text_writer b(right);
    ASSERT_TRUE(b.try_push_back('1'));
    ASSERT_TRUE(b.try_append({right, 5}));
    EXPECT_EQ(b.written(), "112345");
}

template <int Base, typename T>
void check_value(T number) {
    char reference[70];
    const auto result = std::to_chars(reference, reference + sizeof(reference), number, Base);
    ASSERT_EQ(result.ec, std::errc{});
    const std::string_view expected(reference, static_cast<std::size_t>(result.ptr - reference));
    for (std::size_t capacity = 0; capacity <= expected.size() + 1; ++capacity) {
        std::array<char, 75> storage;
        storage.fill('#');
        wjr::text_writer out({storage.data() + 1, capacity + 1});
        ASSERT_TRUE(out.try_push_back(':'));
        const auto before = out.written();
        const bool fits = capacity >= expected.size();
        ASSERT_EQ(wjr::try_append_integer<Base>(out, number), fits);
        EXPECT_EQ(before, ":"sv);
        EXPECT_EQ(out.size(), 1u + (fits ? expected.size() : 0));
        EXPECT_EQ(out.remaining(), fits ? capacity - expected.size() : capacity);
        if (fits) {
            EXPECT_EQ(out.written().substr(1), expected);
            EXPECT_EQ(storage[expected.size() + 2], '#');
        } else if (capacity) {
            EXPECT_TRUE(out.try_push_back('!'));
            EXPECT_EQ(out.written(), ":!"sv);
        }
        EXPECT_EQ(storage.front(), '#');
        EXPECT_EQ(storage[capacity + 2], '#');
    }
}

template <int Base>
void check_radix() {
    check_value<Base>(0);
    check_value<Base>(std::numeric_limits<std::int8_t>::min());
    check_value<Base>(std::numeric_limits<std::int16_t>::min());
    check_value<Base>(std::numeric_limits<std::int32_t>::min());
    check_value<Base>(std::numeric_limits<std::int64_t>::min());
    check_value<Base>(std::numeric_limits<std::uint64_t>::max());
}

TEST(text_writer, integer_boundaries_and_recovery) {
    check_radix<2>();
    check_radix<3>();
    check_radix<4>();
    check_radix<8>();
    check_radix<10>();
    check_radix<16>();
    check_radix<32>();
    check_radix<36>();
}

} // namespace
