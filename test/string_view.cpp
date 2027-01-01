#include <wjr/string_view.hpp>

#include <string>

#include <gtest/gtest.h>

namespace {

using namespace std::string_view_literals;

constexpr bool parse_pair() {
    auto text = "[key=value]"sv;
    if (!wjr::consume_prefix(text, "[") || !wjr::consume_suffix(text, "]"))
        return false;
    const auto fields = wjr::split_once(text, '=');
    return fields && fields->first == "key" && fields->second == "value";
}
static_assert(parse_pair());
static_assert(wjr::starts_with("abc"sv, "a"sv) && wjr::ends_with("abc"sv, "c"sv));
static_assert(!wjr::split_once(std::string_view{}, ':'));

template <typename T>
concept can_split = requires(T text) { wjr::split_once(text, '='); };
static_assert(!can_split<std::string>);

TEST(string_view, consume_is_transactional) {
    const auto original = "abc"sv;
    for (auto token : {""sv, "a"sv, "ab"sv, "abc"sv, "abcd"sv, "bc"sv, "c"sv, "x"sv}) {
        auto front = original;
        auto back = original;
        EXPECT_EQ(wjr::consume_prefix(front, token), original.starts_with(token));
        EXPECT_EQ(wjr::consume_suffix(back, token), original.ends_with(token));
        const auto skipped = original.starts_with(token) ? token.size() : 0;
        const auto dropped = original.ends_with(token) ? token.size() : 0;
        EXPECT_EQ(front, original.substr(skipped));
        EXPECT_EQ(front.data(), original.data() + skipped);
        EXPECT_EQ(back, original.substr(0, original.size() - dropped));
        EXPECT_EQ(back.data(), original.data());
    }
    std::string_view empty;
    EXPECT_TRUE(wjr::consume_prefix(empty, ""));
    EXPECT_TRUE(wjr::consume_suffix(empty, ""));
    EXPECT_FALSE(wjr::consume_prefix(empty, "a"));
    EXPECT_EQ(empty.data(), nullptr);
}

TEST(string_view, split_preserves_empty_fields_and_aliases_input) {
    for (auto text : {""sv, "a"sv, ":"sv, ":b"sv, "a:"sv, "a:b:c"sv, "a\0:b"sv}) {
        const auto fields = wjr::split_once(text, ':');
        const auto pos = text.find(':');
        ASSERT_EQ(fields.has_value(), pos != text.npos);
        if (fields) {
            EXPECT_EQ(fields->first.data(), text.data());
            EXPECT_EQ(fields->second.data(), text.data() + pos + 1);
            EXPECT_EQ(fields->first, text.substr(0, pos));
            EXPECT_EQ(fields->second, text.substr(pos + 1));
        }
    }
    constexpr auto nul = wjr::split_once("a\0b"sv, '\0');
    static_assert(nul && nul->first == "a" && nul->second == "b");
}

struct custom_traits : std::char_traits<char> {};

TEST(string_view, character_and_traits_are_preserved) {
    auto wide = L"a=b;"sv;
    EXPECT_TRUE(wjr::consume_suffix(wide, L";"));
    const auto fields = wjr::split_once(wide, L'=');
    ASSERT_TRUE(fields);
    EXPECT_EQ(fields->second, L"b"sv);

    using view = std::basic_string_view<char, custom_traits>;
    view text("a.b");
    EXPECT_TRUE(wjr::consume_prefix(text, "a"));
    const auto result = wjr::split_once(text, '.');
    static_assert(std::is_same_v<decltype(result->second), view>);
    ASSERT_TRUE(result);
    EXPECT_TRUE(result->first.empty());
    EXPECT_EQ(result->second, view("b"));
}

} // namespace
