#include <wjr/vector.hpp>

#include <memory>
#include <type_traits>
#include <utility>

#include <gtest/gtest.h>

namespace {

struct pinned {
    explicit pinned(int x) noexcept : value(x) {}
    pinned(const pinned &) = delete;
    int value;
};

template <typename V>
concept can_copy_back =
    requires(V &v, const typename V::value_type &x) { v.unchecked_push_back(x); };

static_assert(!can_copy_back<wjr::vector<std::unique_ptr<int>>>);
static_assert(noexcept(wjr::uninitialized_construct_using_allocator(
    std::declval<int *>(), std::declval<std::allocator<int> &>(), 42)));

template <typename V>
void check_reserved(V &v) {
    auto *const ptr = v.data();
    const auto cap = v.capacity();
    static_assert(std::is_same_v<decltype(v.unchecked_emplace_back(1)), int &>);
    EXPECT_EQ(&v.unchecked_emplace_back(1), ptr);
    EXPECT_EQ(&v.unchecked_push_back(std::as_const(v).front()), ptr + 1);
    EXPECT_EQ(&v.unchecked_push_back(3), ptr + 2);
    EXPECT_EQ(v.size(), 3u);
    EXPECT_EQ(v[1], 1);
    EXPECT_EQ(v[2], 3);
    EXPECT_EQ(v.capacity(), cap);
    EXPECT_EQ(v.data(), ptr);
}

TEST(vector_unchecked, uses_existing_storage) {
    wjr::vector<int> vec;
    vec.reserve(3);
    check_reserved(vec);
    wjr::small_vector<int, 3> small;
    check_reserved(small);
    small.clear();
    small.reserve(8);
    check_reserved(small);
    wjr::inplace_vector<int, 3> local;
    check_reserved(local);
    wjr::fixed_vector<int> fixed(3, wjr::in_place_reserve);
    check_reserved(fixed);
}

TEST(vector_unchecked, no_relocation_required) {
    wjr::inplace_vector<pinned, 1> local;
    EXPECT_EQ(local.unchecked_emplace_back(42).value, 42);
    wjr::vector<std::unique_ptr<int>> vec;
    vec.reserve(1);
    auto p = std::make_unique<int>(7);
    EXPECT_EQ(*vec.unchecked_push_back(std::move(p)), 7);
    EXPECT_EQ(p, nullptr);
}

} // namespace
