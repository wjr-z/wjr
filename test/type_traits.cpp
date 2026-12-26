#include <gtest/gtest.h>

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include <wjr/container/detail/vector_size_reference.hpp>
#include <wjr/container/type_traits.hpp>
#include <wjr/type_traits.hpp>

using namespace wjr;

namespace {

static_assert(!container_traits<std::vector<bool>>::is_contiguous_v);
static_assert(!container_traits<std::vector<bool>>::is_trivially_contiguous_v);
static_assert(container_traits<std::vector<char>>::is_contiguous_v);
static_assert(container_traits<std::vector<char>>::is_trivially_contiguous_v);
static_assert(container_traits<std::vector<uint8_t>>::is_contiguous_v);
static_assert(container_traits<std::vector<uint8_t>>::is_trivially_contiguous_v);

struct base {};
struct derived : base {};
static_assert(std::is_same_v<unref_wrapper_t<const std::reference_wrapper<int> &>, int &>);
static_assert(std::is_same_v<unref_wrapper_t<std::reference_wrapper<const int>>, const int &>);
static_assert(std::is_same_v<unref_wrapper_t<int (&)[3]>, int *>);
static_assert(std::is_same_v<unref_wrapper_t<int (&)(double)>, int (*)(double)>);

using size_proxy = default_vector_size_reference<int *, std::size_t>;
static_assert(std::is_same_v<unref_wrapper_t<const size_proxy &>, std::size_t &>);

struct private_base : private base {};
struct other_derived : base {};
struct ambiguous_base : derived, other_derived {};
struct explicit_int {
    explicit operator int() const noexcept;
};

static_assert(!is_derived_from_v<private_base, base>);
static_assert(!is_derived_from_v<ambiguous_base, base>);
static_assert(is_derived_from_v<base, base>);
static_assert(!is_convertible_to_v<explicit_int, int>);
static_assert(is_convertible_to_v<void, void>);
static_assert(!is_convertible_to_v<const int &, int &>);
static_assert(is_bounded_array_v<const int[2][3]>);
static_assert(!is_bounded_array_v<int[]>);
static_assert(is_unbounded_array_v<const int[][3]>);
static_assert(!is_unbounded_array_v<int (&)[3]>);
static_assert(std::is_same_v<remove_cvref_t<const volatile int (&)[2]>, int[2]>);
static_assert(std::is_same_v<remove_cvref_t<int (&)(double)>, int(double)>);
static_assert(!std::is_same_v<remove_cvref<int>, std::remove_cvref<int>>);
static_assert(!std::is_same_v<is_bounded_array<int[2]>, std::is_bounded_array<int[2]>>);

enum class signed_enum : int8_t { minimum = INT8_MIN, maximum = INT8_MAX };
enum class unsigned_enum : uint64_t { zero = 0, maximum = UINT64_MAX };
enum unscoped_enum : unsigned { unscoped_value = 42 };

template <typename T, typename = void>
struct has_to_underlying : std::false_type {};

template <typename T>
struct has_to_underlying<T, std::void_t<decltype(wjr::to_underlying(std::declval<T>()))>>
    : std::true_type {};

struct not_swappable {
    not_swappable() = delete;
    not_swappable(const not_swappable &) = delete;
    not_swappable(not_swappable &&) = delete;
    not_swappable &operator=(const not_swappable &) = delete;
    not_swappable &operator=(not_swappable &&) = delete;
    ~not_swappable() = default;
};

template <typename T>
concept byte_convertible = requires(T value) {
    { wjr::to_u8(value) } -> std::same_as<uint8_t>;
    { wjr::to_char(value) } -> std::same_as<char>;
};

template <typename T>
concept sign_convertible = requires(T value) {
    wjr::to_signed(value);
    wjr::to_unsigned(value);
};

static_assert(byte_integral<char> && byte_integral<signed char> && byte_integral<unsigned char>);
static_assert(byte_integral<char8_t> && byte_integral<const volatile char>);
static_assert(!byte_integral<bool> && byte_integral<const bool>);
static_assert(!byte_integral<void> && !byte_integral<int *> && !byte_integral<char &>);
static_assert(byte_convertible<char> && byte_convertible<const unsigned char &>);
static_assert(!byte_convertible<bool> && !byte_convertible<int>);
static_assert(!byte_convertible<float> && !byte_convertible<std::byte>);
static_assert(sign_convertible<const unsigned long &> && sign_convertible<char8_t>);
static_assert(!sign_convertible<bool> && !sign_convertible<float>);
static_assert(!sign_convertible<signed_enum> && !sign_convertible<base>);
static_assert(std::same_as<decltype(to_signed(uint64_t{})), int64_t>);
static_assert(std::same_as<decltype(to_unsigned(int64_t{})), uint64_t>);
static_assert(to_u8<signed char>(-1) == UINT8_MAX);
static_assert(to_u8<const bool>(true) == 1);
static_assert(noexcept(to_u8('x')) && noexcept(to_char(uint8_t{})));
static_assert(noexcept(to_signed(uint32_t{})) && noexcept(to_unsigned(int32_t{})));

static_assert(in_place_max.operator int() == std::numeric_limits<int>::max());
static_assert(in_place_min.operator int() == std::numeric_limits<int>::min());
static_assert(is_void_or_v<void, std::false_type>);
static_assert(!is_void_or_v<int, std::false_type>);
static_assert(
    std::is_same_v<multi_conditional_t<std::false_type, int, std::true_type, long, char>, long>);
static_assert(is_any_of_v<int, char, int, long>);
static_assert(!is_any_of_v<int, char, long>);
static_assert(std::is_same_v<remove_cvref_t<const int &>, int>);
static_assert(std::is_same_v<uint_t<32>, uint32_t>);
static_assert(std::is_same_v<int_t<64>, int64_t>);
static_assert(std::is_same_v<usint_t<32, true>, int32_t>);
static_assert(std::is_same_v<usint_t<32, false>, uint32_t>);
static_assert(is_nonbool_integral_v<int> && !is_nonbool_integral_v<bool>);
static_assert(is_unsigned_integral_v<unsigned> && !is_unsigned_integral_v<int>);
static_assert(is_signed_integral_v<int> && !is_signed_integral_v<unsigned>);
static_assert(is_nonbool_unsigned_integral_v<unsigned>);
static_assert(is_nonbool_signed_integral_v<int>);
static_assert(to_u8('A') == uint8_t('A'));
static_assert(to_char(uint8_t('A')) == 'A');
static_assert(std::is_same_v<add_restrict_t<int *>, int * WJR_RESTRICT>);
static_assert(is_swappable_v<int> && !is_swappable_v<not_swappable>);
static_assert(std::is_same_v<unref_wrapper_t<std::reference_wrapper<int>>, int &>);
static_assert(is_default_convertible_v<int>);
static_assert(get_place_index_v<std::in_place_index_t<3>> == 3);
static_assert(is_derived_from_v<derived, base>);
static_assert(!is_derived_from_v<base, derived>);
static_assert(is_convertible_to_v<int, long>);
static_assert(!is_convertible_to_v<std::string, int>);
static_assert(to_signed(uint32_t(3)) == 3);
static_assert(to_unsigned(int32_t(-1)) == UINT32_MAX);
static_assert(cmp_equal(-1, -1));
static_assert(!cmp_equal(-1, uint32_t(1)));
static_assert(cmp_less(-1, uint32_t(1)));
static_assert(cmp_greater(uint32_t(1), -1));
static_assert(cmp_less_equal(-1, uint32_t(1)));
static_assert(cmp_greater_equal(uint32_t(1), -1));
static_assert(in_range<int8_t>(int16_t(127)));
static_assert(!in_range<int8_t>(int16_t(128)));
static_assert(in_range<uint8_t>(int16_t(127)));
static_assert(!in_range<uint8_t>(int16_t(-1)));
static_assert(is_value_preserving_v<uint8_t, uint16_t>);
static_assert(!is_value_preserving_v<uint16_t, uint8_t>);
static_assert(is_value_preserving_or_int_v<int, uint8_t>);
static_assert(wjr::to_underlying(signed_enum::minimum) == INT8_MIN);
static_assert(wjr::to_underlying(signed_enum::maximum) == INT8_MAX);
static_assert(wjr::to_underlying(unsigned_enum::zero) == 0);
static_assert(wjr::to_underlying(unsigned_enum::maximum) == UINT64_MAX);
static_assert(wjr::to_underlying(unscoped_value) == 42);
static_assert(std::is_same_v<decltype(wjr::to_underlying(signed_enum::minimum)), int8_t>);
static_assert(std::is_same_v<decltype(wjr::to_underlying(unsigned_enum::maximum)), uint64_t>);
static_assert(noexcept(wjr::to_underlying(signed_enum::minimum)));
static_assert(has_to_underlying<signed_enum>::value);
static_assert(has_to_underlying<const unsigned_enum &>::value);
static_assert(has_to_underlying<std::byte>::value);
static_assert(wjr::to_underlying(std::byte{0xff}) == 0xff);
static_assert(!has_to_underlying<int>::value);
static_assert(!has_to_underlying<bool>::value);
static_assert(!has_to_underlying<std::string>::value);

} // namespace

TEST(type_traits, runtime_conversions) {
    EXPECT_EQ(static_cast<uint64_t>(in_place_max), UINT64_MAX);
    EXPECT_EQ(static_cast<int64_t>(in_place_min), INT64_MIN);
    EXPECT_EQ(to_u8(uint8_t(0x7f)), uint8_t(0x7f));
    EXPECT_EQ(to_char(uint8_t('w')), 'w');
    EXPECT_TRUE(cmp_not_equal(1, 2));
    EXPECT_TRUE(cmp_less_equal(1, 1));
    EXPECT_TRUE(cmp_greater_equal(2, 1));
}