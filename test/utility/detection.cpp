#include <wjr/container/vector.hpp>
#include <wjr/crtp/trivially_allocator_base.hpp>
#include <wjr/iterator/detail.hpp>

#include <iterator>
#include <type_traits>
#include <utility>
#include <vector>

struct hidden_iterator_category {};
template <>
struct std::iterator_traits<hidden_iterator_category> {
private:
    using iterator_category = std::input_iterator_tag;
};

namespace {
static_assert(!wjr::is_iterator_v<hidden_iterator_category>);
static_assert(!wjr::is_input_iterator_v<hidden_iterator_category>);

WJR_REGISTER_HAS_TYPE(sum, (std::declval<Args>() + ...));
WJR_REGISTER_HAS_TYPE(call, std::declval<T &>()(std::declval<Args>()...), T);
WJR_REGISTER_HAS_TYPE(assign, std::declval<T &>() = std::declval<U>(), T, U);

struct incomplete;
struct callable {
    incomplete operator()(int) &;
    void operator()() &;
    void operator()(int, int) = delete;
};

struct custom {};
template <>
struct has_call<custom> : std::true_type {};

static_assert(!has_sum_v<> && has_sum_v<int, long> && !has_sum_v<int, custom>);
static_assert(has_call_v<callable> && has_call_v<callable, int>);
static_assert(!has_call_v<callable, int, int> && !has_call_v<const callable>);
static_assert(has_call_v<custom> && !has_call_v<custom, int>);
static_assert(has_assign_v<int, int> && !has_assign_v<const int, int>);
static_assert(std::is_base_of_v<std::true_type, has_call<callable, int>>);

struct hidden {
private:
    using grow_storage_type = int;
    using is_trivially_allocator = std::true_type;
};
struct storage {
    using grow_storage_type = hidden;
    using is_trivially_allocator = std::true_type;
};
static_assert(std::is_same_v<wjr::detail::get_grow_storage_t<hidden>, hidden>);
static_assert(std::is_same_v<wjr::detail::get_grow_storage_t<storage>, hidden>);
static_assert(!wjr::is_trivially_allocator_v<hidden> && wjr::is_trivially_allocator_v<storage>);
using output = std::back_insert_iterator<std::vector<int>>;
static_assert(std::is_void_v<wjr::iterator_value_t<output>>);
static_assert(wjr::is_output_iterator_v<output> && !wjr::is_input_iterator_v<output>);
static_assert(!wjr::is_iterator_v<custom> && !wjr::is_input_iterator_v<custom>);
static_assert(wjr::is_input_iterator_v<int *>);
static_assert(wjr::is_value_preserving_v<short, int> && !wjr::is_value_preserving_v<double, int>);

} // namespace
