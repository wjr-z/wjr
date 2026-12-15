#include <wjr/functional.hpp>

#include <memory>
#include <type_traits>

#include <gtest/gtest.h>

namespace {

struct counter {
    int value;
    int add(int n) & noexcept { return value += n; }
    int read() const noexcept { return value; }
    int throwing() const { return value; }
    int cv_read() const volatile noexcept { return value; }
    int take(std::unique_ptr<int> n) { return value += *n; }
    counter *operator&() = delete;
};

struct prefix {
    int ignored;
};

struct derived_counter : prefix, counter {};

int add_ref(counter &c, int n) noexcept { return c.add(n); }
int read_ptr(const counter *c) noexcept { return c ? c->value : -1; }

using mutator = wjr::function_ref<int(int) noexcept>;
using observer = wjr::function_ref<int() const noexcept>;
using add_tag = wjr::nontype_t<&counter::add>;
using read_tag = wjr::nontype_t<&counter::read>;

static_assert(std::is_trivially_copyable_v<mutator>);
static_assert(sizeof(mutator) == 2 * sizeof(void *));
static_assert(std::is_nothrow_constructible_v<mutator, add_tag, counter &>);
static_assert(std::is_nothrow_constructible_v<mutator, add_tag, counter *>);
static_assert(!std::is_constructible_v<mutator, add_tag, const counter &>);
static_assert(!std::is_constructible_v<mutator, add_tag, const counter *>);
static_assert(!std::is_constructible_v<wjr::function_ref<int(int) const>, add_tag, counter &>);
static_assert(!std::is_constructible_v<wjr::function_ref<int(int) const>, add_tag, counter *>);
static_assert(!std::is_constructible_v<observer, read_tag, counter>);
static_assert(!std::is_constructible_v<observer, read_tag, const counter &&>);
static_assert(!std::is_constructible_v<observer, wjr::nontype_t<&counter::throwing>, counter &>);
static_assert(std::is_constructible_v<wjr::function_ref<int()>, wjr::nontype_t<&counter::throwing>,
                                      counter &>);
static_assert(!std::is_constructible_v<observer, read_tag, int *>);

static_assert(!std::is_constructible_v<wjr::function_ref<const int &()>, read_tag, counter &>);
static_assert(!std::is_constructible_v<wjr::function_ref<const long &()>,
                                       wjr::nontype_t<&counter::value>, counter &>);

TEST(function_ref_bind, binds_object_and_copies_pointer_value) {
    counter c{10}, other{100};
    counter *ptr = std::addressof(c);
    const mutator by_ref(wjr::nontype<&counter::add>, c);
    mutator by_ptr(wjr::nontype<&counter::add>, ptr);
    ptr = std::addressof(other);
    auto copy = by_ptr;
    by_ptr = mutator(wjr::nontype<&counter::add>, ptr);
    EXPECT_EQ(by_ref(1), 11);
    EXPECT_EQ(copy(2), 13);
    EXPECT_EQ(by_ptr(3), 103);
}

TEST(function_ref_bind, preserves_qualifiers_base_adjustment_and_reference_results) {
    derived_counter c{{99}, {5}};
    wjr::function_ref<int &() noexcept> field(wjr::nontype<&counter::value>, c);
    const observer read(wjr::nontype<&counter::read>, std::addressof(c));
    const wjr::function_ref<const int &() const noexcept> cref(wjr::nontype<&counter::value>, c);
    field() = 7;
    EXPECT_EQ(read(), 7);
    EXPECT_EQ(std::addressof(cref()), std::addressof(c.value));
    EXPECT_EQ(c.ignored, 99);
    const volatile counter cv{11};
    const observer read_cv(wjr::nontype<&counter::cv_read>, cv);
    EXPECT_EQ(read_cv(), 11);
}

TEST(function_ref_bind, binds_free_functions_and_forwards_move_only_arguments) {
    counter c{3};
    const mutator change(wjr::nontype<&add_ref>, c);
    const observer read(wjr::nontype<&read_ptr>, std::addressof(c));
    const observer empty(wjr::nontype<&read_ptr>, static_cast<counter *>(nullptr));
    EXPECT_EQ(change(4), 7);
    EXPECT_EQ(read(), 7);
    EXPECT_EQ(empty(), -1);
    wjr::function_ref<int(std::unique_ptr<int>)> take(wjr::nontype<&counter::take>, c);
    auto ptr = std::make_unique<int>(8);
    EXPECT_EQ(take(std::move(ptr)), 15);
    EXPECT_FALSE(ptr);
}

} // namespace
