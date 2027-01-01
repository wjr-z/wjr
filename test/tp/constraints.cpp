#include <wjr/tp/algorithm.hpp>

#include <type_traits>

namespace {
using namespace wjr;

template <typename...>
struct pack {};
template <typename T>
using member = typename T::type;
template <typename T>
concept deferred_member = requires { typename tp_defer_t<member, T>; };

struct incomplete;
struct hidden {
private:
    using type = int;
};
static_assert(!tp_is_valid_v<member, hidden>);
using one = std::integral_constant<int, 1>;
using two = std::integral_constant<int, 2>;
using three = std::integral_constant<int, 3>;
static_assert(tp_is_valid_v<member, one> && !tp_is_valid_v<member, incomplete>);
static_assert(!tp_is_valid_v<member> && !tp_is_valid_v<member, one, two>);
static_assert(std::is_same_v<tp_defer_t<member, one>, one>);
static_assert(!deferred_member<int>);
using bound = tp_bind<pack, tp_arg<1>, int, tp_arg<0>>;
static_assert(std::is_same_v<bound::fn<one, two>, pack<two, int, one>>);

using seq = pack<one, two>;
using fill = tp_list<three>;
static_assert(std::is_same_v<tp_resize_t<seq, 0, fill>, pack<>>);
static_assert(std::is_same_v<tp_resize_t<seq, 1, fill>, pack<one>>);
static_assert(std::is_same_v<tp_resize_t<seq, 2, fill>, seq>);
static_assert(std::is_same_v<tp_resize_t<seq, 4, fill>, pack<one, two, three, three>>);
static_assert(std::is_same_v<tp_resize<seq, 4, fill>::tyep, tp_resize_t<seq, 4, fill>>);
static_assert(std::is_same_v<tp_product_t<pack, seq, pack<>>, tp_list<>>);
static_assert(std::is_same_v<tp_product_t<pack>, tp_list<pack<>>>);

template <typename T>
struct match : std::integral_constant<int, T::value == 2> {};
// Once the predicate succeeds, it must not be instantiated on incomplete.
static_assert(tp_find_if_v<pack<one, two, incomplete>, match> == 1);
static_assert(tp_find_if_v<pack<>, match> == static_cast<size_t>(-1));
static_assert(tp_find_if_v<pack<one, three>, match> == static_cast<size_t>(-1));

template <typename T, typename U>
struct less : std::integral_constant<int, (T::value < U::value)> {};
using other = tp_list<two, three>;
// Predicates historically accepted integral constants, not just bool.
template <typename L, typename R>
struct int_less : std::integral_constant<int, (L::value < R::value)> {};
static_assert(
    std::is_same_v<tp_merge_t<pack<two>, pack<one, three>, int_less>, tp_list<one, two, three>>);
static_assert(
    std::is_same_v<tp_exclude_t<pack<one, three>, pack<two, three>, int_less>, pack<one>>);
static_assert(std::is_same_v<tp_merge_t<pack<>, pack<two>>, tp_list<two>>);
static_assert(std::is_same_v<tp_exclude_t<pack<two>, pack<>>, pack<two>>);

static_assert(std::is_same_v<tp_merge_t<seq, other, less>, tp_list<one, two, two, three>>);
static_assert(std::is_same_v<tp_merge_t<pack<>, tp_list<>>, tp_list<>>);
static_assert(std::is_same_v<tp_exclude_t<seq, other, less>, pack<one>>);
static_assert(std::is_same_v<tp_exclude_t<other, seq, less>, tp_list<three>>);
static_assert(std::is_same_v<tp_exclude_t<pack<>, tp_list<>>, pack<>>);
static_assert(std::is_same_v<tp_exclude_t<pack<one, one>, tp_list<one>>, pack<one>>);
} // namespace
