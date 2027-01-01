#include <wjr/bitset.hpp>

#include <algorithm>
#include <array>
#include <iterator>
#include <locale>
#include <ranges>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>

#include <gtest/gtest.h>

namespace {

using bits = wjr::bitset<130>;
static_assert(std::ranges::random_access_range<bits>);
static_assert(std::ranges::random_access_range<const bits>);
static_assert(std::ranges::sized_range<bits>);
static_assert(std::ranges::common_range<bits>);
static_assert(std::output_iterator<bits::iterator, bool>);
static_assert(std::indirectly_copyable<bits::const_iterator, bits::iterator>);
static_assert(std::permutable<bits::iterator>);
static_assert(std::sortable<bits::iterator>);
static_assert(!std::output_iterator<bits::const_iterator, bool>);
static_assert(!std::ranges::contiguous_range<bits>);
static_assert(std::same_as<std::iter_rvalue_reference_t<bits::iterator>, bool>);
static_assert(sizeof(bits) == 3 * sizeof(uint64_t));

template <typename Char>
concept can_encode = requires(const bits &value, Char *out, Char zero, Char one) {
    { value.to_chars_unchecked(out, zero, one) } noexcept -> std::same_as<Char *>;
};
struct throwing_assignment {
    throwing_assignment &operator=(const throwing_assignment &) noexcept(false);
};
static_assert(can_encode<char> && can_encode<wchar_t> && can_encode<char8_t>);
static_assert(can_encode<char16_t> && can_encode<char32_t>);
static_assert(!can_encode<const char> && !can_encode<std::string> &&
              !can_encode<throwing_assignment>);

constexpr bool constant_range_operations() {
    wjr::bitset<9> value(0b100001001);
    std::ranges::reverse(value);
    if (value[0] != true || value[5] != true || value[8] != true) {
        return false;
    }
    std::ranges::fill(value, false);
    value.begin()[4] = true;
    return std::ranges::count(value, true) == 1 && *std::next(value.cbegin(), 4);
}
static_assert(constant_range_operations());

constexpr bool constant_set_bits() {
    bits a;
    a.set(129).set(0).set(63).set(64);
    std::array<size_t, 4> positions{};
    size_t n = 0;
    a.for_each_set_bit([&](size_t i) { positions[n++] = i; });
    return n == 4 && positions == std::array<size_t, 4>{0, 63, 64, 129} &&
           a.intersection_count(bits(1)) == 1 && a.intersection_count(a) == 4;
}
static_assert(constant_set_bits());
static_assert(noexcept(bits{}.for_each_set_bit([](size_t) noexcept {})));
static_assert(!noexcept(bits{}.for_each_set_bit([](size_t) {})));

static_assert([] {
    char output[9]{};
    return wjr::bitset<9>(257).to_chars_unchecked(output) == output + 9 &&
           std::string_view(output, 9) == "100000001";
}());

TEST(bitset_ranges, format_all_byte_values_and_partial_word_without_overwriting_guards) {
    for (unsigned byte = 0; byte < 256; ++byte) {
        wjr::bitset<73> value;
        for (size_t i = 0; i < value.size(); ++i) {
            value.set(i, (byte >> (i % 8)) & 1);
        }
        for (auto alphabet : {std::array{'0', '1'}, std::array{'Y', 'N'}, std::array{'x', 'x'},
                              std::array{'\0', static_cast<char>(0xff)}}) {
            std::array<char, 75> output;
            output.fill('#');
            auto *end = value.to_chars_unchecked(output.data() + 1, alphabet[0], alphabet[1]);
            EXPECT_EQ(end, output.data() + 74);
            EXPECT_EQ(output.front(), '#');
            EXPECT_EQ(output.back(), '#');
            for (size_t i = 0; i < value.size(); ++i) {
                ASSERT_EQ(output[73 - i], alphabet[value.test(i)]);
            }
            EXPECT_EQ(value.to_string(alphabet[0], alphabet[1]),
                      std::string_view(output.data() + 1, 73));
        }
    }
}

template <size_t N>
void check_word_operations() {
    wjr::bitset<N> a;
    wjr::bitset<N> b;
    for (size_t step : {1, 2, 7, 31, 63, 64, 65, 127}) {
        a.reset();
        b.reset();
        for (size_t i = 0; i < N; i += step) {
            a.set(i);
        }
        for (size_t i = 1; i < N; i += 3) {
            b.set(i);
        }
        size_t count = 0;
        size_t common = 0;
        std::string expected(N, '0');
        std::wstring wide(N, L'_');
        for (size_t i = 0; i < N; ++i) {
            if (a.test(i)) {
                expected[N - 1 - i] = '1';
                wide[N - 1 - i] = L'+';
                common += b.test(i);
            }
        }
        EXPECT_EQ(a.to_string(), expected);
        EXPECT_EQ(a.to_string(L'_', L'+'), wide);
        a.for_each_set_bit([&](size_t i) { EXPECT_EQ(i, count++ * step); });
        EXPECT_EQ(count, a.count());
        EXPECT_EQ(a.intersection_count(b), common);
        EXPECT_EQ(b.intersection_count(a), common);
        EXPECT_EQ(a.intersection_count(a), count);
    }
}

TEST(bitset_ranges, word_operations_visit_only_logical_bits_in_order) {
    check_word_operations<1>();
    check_word_operations<31>();
    check_word_operations<32>();
    check_word_operations<33>();
    check_word_operations<63>();
    check_word_operations<64>();
    check_word_operations<65>();
    check_word_operations<130>();
    check_word_operations<4096>();
    bits value;
    value.data()[2] = ~uint64_t(3);
    value.for_each_set_bit([](size_t) { FAIL() << "padding bit visited"; });
    EXPECT_EQ(value.intersection_count(value), 0);
}

TEST(bitset_ranges, set_bit_callback_propagates_exceptions) {
    bits value;
    value.set(3).set(67).set(128);
    size_t calls = 0;
    EXPECT_THROW(value.for_each_set_bit([&](size_t i) {
        ++calls;
        if (i == 67) {
            throw std::runtime_error("stop");
        }
    }),
                 std::runtime_error);
    EXPECT_EQ(calls, 2);
}

TEST(bitset_ranges, stream_uses_the_output_locale) {
    struct binary_digits : std::ctype<wchar_t> {
        wchar_t do_widen(char c) const override {
            return c == '0' ? L'.' : c == '1' ? L'+' : static_cast<wchar_t>(c);
        }
    };
    std::wostringstream out;
    out.imbue(std::locale(std::locale::classic(), new binary_digits));
    out << wjr::bitset<9>(257);
    EXPECT_EQ(out.str(), L"+.......+");
}

TEST(bitset_ranges, word_results_preserve_inputs_and_tail_bits) {
    bits a, b;
    a.set(0).set(32).set(63).set(64).set(129);
    b.set(0).set(31).set(64).set(128);
    const auto both = a & b;
    const auto either = a | b;
    const auto different = a ^ b;
    const auto inverted = ~a;
    EXPECT_EQ(a.count(), 5);
    EXPECT_EQ(b.count(), 4);
    EXPECT_EQ(inverted.count(), bits::size() - a.count());
    EXPECT_EQ((a ^ a).count(), 0);
    for (size_t i = 0; i < bits::size(); ++i) {
        EXPECT_EQ(both[i], a.test(i) && b.test(i));
        EXPECT_EQ(either[i], a.test(i) || b.test(i));
        EXPECT_EQ(different[i], a.test(i) != b.test(i));
        EXPECT_EQ(inverted[i], !a.test(i));
    }
}

TEST(bitset_ranges, random_access_and_const_traversal) {
    bits value;
    value.set(0).set(32).set(64).set(129);
    EXPECT_EQ(value.end() - value.begin(), 130);
    EXPECT_EQ(value.begin() - value.end(), -130);
    EXPECT_EQ(value.cend() - value.begin(), 130);
    EXPECT_EQ(value.end() - value.cbegin(), 130);
    EXPECT_EQ(std::ranges::distance(value), 130);
    EXPECT_EQ(std::ranges::count(std::as_const(value), true), 4);
    EXPECT_TRUE(*value.rbegin());
    EXPECT_TRUE(*value.crbegin());
    EXPECT_EQ(value.crend() - value.crbegin(), 130);
    EXPECT_TRUE(*(64 + value.begin()));
}

TEST(bitset_ranges, copy_and_fill_exclude_padding) {
    bits value;
    std::array<bool, 130> expected{};
    for (size_t index = 0; index < expected.size(); ++index) {
        expected[index] = index % 3 == 1;
    }
    std::ranges::copy(expected, value.begin());
    EXPECT_TRUE(std::ranges::equal(expected, value));
    std::array<bool, 130> copied{};
    std::ranges::copy(std::as_const(value), copied.begin());
    EXPECT_EQ(copied, expected);
    std::ranges::fill(value, true);
    EXPECT_EQ(value.count(), value.size());
    EXPECT_EQ(value.data()[2], 3);
    std::ranges::fill(value, false);
    EXPECT_TRUE(value.none());
}

TEST(bitset_ranges, proxy_exchange_preserves_bindings) {
    bits lhs;
    bits rhs;
    lhs.set(1).set(65);
    auto first = lhs[1];
    auto second = lhs[2];
    using std::swap;
    swap(first, second);
    EXPECT_FALSE(lhs[1]);
    EXPECT_TRUE(lhs[2]);
    first = true;
    EXPECT_TRUE(lhs[1]);
    std::ranges::iter_swap(lhs.begin() + 65, rhs.begin() + 129);
    EXPECT_FALSE(lhs[65]);
    EXPECT_TRUE(rhs[129]);
    std::ranges::iter_swap(rhs.begin() + 129, rhs.begin() + 129);
    EXPECT_TRUE(rhs[129]);
    const auto proxy = rhs[129];
    proxy = false;
    EXPECT_FALSE(rhs[129]);
    proxy = lhs[1];
    EXPECT_TRUE(rhs[129]);
}

TEST(bitset_ranges, permutation_algorithms_across_words) {
    bits value;
    std::array<bool, 130> expected{};
    for (size_t index = 0; index < expected.size(); ++index) {
        expected[index] = index % 5 == 0;
    }
    std::ranges::copy(expected, value.begin());
    std::ranges::reverse(value);
    std::ranges::reverse(expected);
    EXPECT_TRUE(std::ranges::equal(value, expected));
    std::ranges::rotate(value, value.begin() + 33);
    std::ranges::rotate(expected, expected.begin() + 33);
    EXPECT_TRUE(std::ranges::equal(value, expected));
    std::ranges::sort(value);
    std::ranges::sort(expected);
    EXPECT_TRUE(std::ranges::equal(value, expected));
    EXPECT_EQ(value.count(), 26);
    EXPECT_EQ(value.data()[2] & ~uint64_t(3), 0);
}

TEST(bitset_ranges, single_bit_and_word_boundary_ranges) {
    wjr::bitset<1> one;
    std::ranges::fill(one, true);
    EXPECT_TRUE(one[0]);
    EXPECT_EQ(one.end() - one.begin(), 1);
    wjr::bitset<64> word;
    std::ranges::fill(word, true);
    EXPECT_EQ(word.count(), 64);
    std::ranges::copy(one, word.begin());
    EXPECT_EQ(word.count(), 64);
}

} // namespace
