#include <wjr/crtp/class_base.hpp>
#include <wjr/type_traits.hpp>

#include <type_traits>
#include <utility>

namespace {

struct tag {};

static_assert(!std::is_default_constructible_v<wjr::enable_default_constructor_base<false, tag>>);
static_assert(!std::is_destructible_v<wjr::enable_destructor_base<false, tag>>);
static_assert(!std::is_copy_constructible_v<wjr::enable_copy_constructor_base<false, tag>>);
static_assert(!std::is_copy_assignable_v<wjr::enable_copy_assignment_base<false, tag>>);

// Removing the disabled move overload would allow the copy overload to accept rvalues.
using no_move_ctor = wjr::enable_move_constructor_base<false, tag>;
using no_move_assign = wjr::enable_move_assignment_base<false, tag>;
static_assert(std::is_trivially_copy_constructible_v<no_move_ctor>);
static_assert(!std::is_move_constructible_v<no_move_ctor>);
static_assert(std::is_trivially_copy_assignable_v<no_move_assign>);
static_assert(!std::is_move_assignable_v<no_move_assign>);

template <std::size_t Mask>
constexpr bool check_members() {
    constexpr bool init = (Mask & 1) != 0;
    constexpr bool copy = (Mask & 2) != 0;
    constexpr bool move = (Mask & 4) != 0;
    constexpr bool copy_assign = (Mask & 8) != 0;
    constexpr bool move_assign = (Mask & 16) != 0;
    using base =
        wjr::enable_special_members_base<init, true, copy, move, copy_assign, move_assign, tag>;
    // A deleted defaulted move in the combined base allows fallback to a copy.
    return std::is_empty_v<base> && std::is_trivially_destructible_v<base> &&
           std::is_default_constructible_v<base> == init &&
           std::is_trivially_default_constructible_v<base> == init &&
           std::is_nothrow_default_constructible_v<base> == init &&
           std::is_copy_constructible_v<base> == copy &&
           std::is_trivially_copy_constructible_v<base> == copy &&
           std::is_nothrow_copy_constructible_v<base> == copy &&
           std::is_move_constructible_v<base> == (move || copy) &&
           std::is_trivially_move_constructible_v<base> == (move || copy) &&
           std::is_nothrow_move_constructible_v<base> == (move || copy) &&
           std::is_copy_assignable_v<base> == copy_assign &&
           std::is_trivially_copy_assignable_v<base> == copy_assign &&
           std::is_nothrow_copy_assignable_v<base> == copy_assign &&
           std::is_move_assignable_v<base> == (move_assign || copy_assign) &&
           std::is_trivially_move_assignable_v<base> == (move_assign || copy_assign) &&
           std::is_nothrow_move_assignable_v<base> == (move_assign || copy_assign);
}

template <std::size_t... I>
constexpr bool check_combinations(std::index_sequence<I...>) {
    return (check_members<I>() && ...);
}
static_assert(check_combinations(std::make_index_sequence<32>{}));

using no_default = wjr::enable_special_members_base<false, true, true, true, true, true, tag>;
struct tagged : no_default {
    constexpr explicit tagged(int n) noexcept
        : no_default(wjr::enable_default_constructor), value(n) {}
    int value;
};

static_assert(!std::is_constructible_v<no_default, wjr::enable_default_constructor_t>);
static_assert(tagged(42).value == 42);
static_assert(sizeof(tagged) == sizeof(int) && alignof(tagged) == alignof(int));
static_assert(std::is_trivially_copyable_v<tagged>);
static_assert(wjr::get_relocate_mode_v<tagged> == wjr::relocate_t::trivial);

} // namespace
