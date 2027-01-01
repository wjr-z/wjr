#include <wjr/vector.hpp>

#include <memory>
#include <type_traits>

#include <gtest/gtest.h>

namespace {

using heap = wjr::vector<int>::storage_type;
using local = wjr::inplace_vector<int, 4>::storage_type;
using small = wjr::small_vector<int, 4>::storage_type;
using fixed = wjr::fixed_vector<int>::storage_type;

template <typename S>
using capabilities = wjr::vector_detail::storage_capabilities<S>;

struct read_only : local {
    size_type size() const noexcept { return 0; }
};

struct missing_const_data : local {
    pointer data() noexcept { return nullptr; }
};

static_assert(wjr::vector_detail::storage<heap>);
static_assert(wjr::vector_detail::storage<local>);
static_assert(wjr::vector_detail::storage<small>);
static_assert(wjr::vector_detail::storage<fixed>);
static_assert(!wjr::vector_detail::storage<read_only>);
static_assert(!wjr::vector_detail::storage<missing_const_data>);
static_assert(!wjr::vector_detail::storage<int>);

static_assert(std::is_same_v<capabilities<heap>::grow_storage_type, heap>);
static_assert(std::is_same_v<capabilities<small>::grow_storage_type, small::grow_storage_type>);
static_assert(!wjr::vector_detail::storage<small::grow_storage_type>);
static_assert(std::is_same_v<capabilities<local>::size_reference, local::size_type &>);
static_assert(!std::is_reference_v<capabilities<heap>::size_reference>);
static_assert(capabilities<heap>::has_deallocate_nonnull);
static_assert(capabilities<heap>::has_destroy_and_deallocate);
static_assert(!capabilities<local>::has_deallocate_nonnull);
static_assert(!capabilities<local>::has_destroy_and_deallocate);
static_assert(capabilities<local>::nothrow_construct<local>);
static_assert(capabilities<heap>::nothrow_take<heap>);
static_assert(capabilities<heap>::nothrow_swap);

// A fixed policy only needs the operations used by its vector. In particular,
// querying and appending do not depend on any heap or transfer hooks.
struct embedded : wjr::vector_storage_traits<int, std::allocator<int>> {
    using is_reallocatable = std::false_type;
    int elements[4];
    size_type used = 0;

    pointer data() noexcept { return elements; }
    const_pointer data() const noexcept { return elements; }
    size_type &size() noexcept { return used; }
    size_type size() const noexcept { return used; }
    static constexpr size_type capacity() noexcept { return 4; }
    static void deallocate(allocator_type &) noexcept {}
};

static_assert(wjr::vector_detail::storage<embedded>);
static_assert(!capabilities<embedded>::has_empty);
static_assert(!capabilities<embedded>::has_shrink_to_fit);
static_assert(!capabilities<embedded>::nothrow_take<embedded>);

TEST(vector_storage_traits, inherited_aliases_and_optional_hook_fallbacks) {
    wjr::basic_vector<embedded> v;
    EXPECT_TRUE(v.empty());
    v.emplace_back(5);
    v.push_back(9);
    v.shrink_to_fit();
    EXPECT_EQ(v.capacity(), 4u);
    EXPECT_EQ(v.size(), 2u);
    EXPECT_EQ(v.front(), 5);
    EXPECT_EQ(v.back(), 9);
    v.clear();
    EXPECT_TRUE(v.empty());
}

// These hooks can only be called on an owner, never on a temporary.
struct hooked : heap {
    int *shrinks = nullptr;
    int *releases = nullptr;

    bool empty() const & noexcept { return size() == 0; }
    void shrink_to_fit() & noexcept { ++*shrinks; }
    void destroy_and_deallocate(allocator_type &al) & noexcept {
        if (releases)
            ++*releases;
        heap::destroy_and_deallocate(al);
    }
};

static_assert(capabilities<hooked>::has_empty);
static_assert(capabilities<hooked>::has_shrink_to_fit);
static_assert(capabilities<hooked>::has_destroy_and_deallocate);

TEST(vector_storage_traits, dispatches_on_the_actual_receiver) {
    int shrinks = 0;
    int releases = 0;
    {
        wjr::basic_vector<hooked> v;
        EXPECT_TRUE(v.empty());
        v.reserve(8);
        v.push_back(42);
        v.get_storage().shrinks = &shrinks;
        v.get_storage().releases = &releases;
        v.shrink_to_fit();
        EXPECT_EQ(shrinks, 1);
        EXPECT_FALSE(v.empty());
        EXPECT_EQ(v.front(), 42);
    }
    EXPECT_EQ(releases, 1);
}

struct throwing_move {
    throwing_move() = default;
    throwing_move(throwing_move &&) noexcept(false) {}
};

using owner = wjr::small_vector<throwing_move, 4>::storage_type;
static_assert(!capabilities<owner>::nothrow_take<owner>);
static_assert(capabilities<owner>::nothrow_take<owner::grow_storage_type>);

} // namespace
