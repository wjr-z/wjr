#include <wjr/vector.hpp>

#include <algorithm>
#include <cstddef>
#include <limits>
#include <memory_resource>
#include <stdexcept>
#include <string>

#include <gtest/gtest.h>

namespace {

constexpr auto empty_write = [](auto *, std::size_t) noexcept { return 0u; };

template <typename V, typename Op = decltype(empty_write)>
concept writable = requires(V &v, Op op) {
    { v.overwrite_buffer(op) } noexcept;
    v.append_and_overwrite(1, op);
};

static_assert(writable<wjr::vector<std::byte>>);
static_assert(!writable<wjr::vector<std::string>>);
static_assert(!writable<wjr::vector<bool>>);
static_assert(!writable<wjr::vector<int, std::pmr::polymorphic_allocator<int>>>);
static_assert(!writable<wjr::vector<int>, decltype([](int *, size_t) { return 1; })>);
static_assert(!writable<wjr::vector<int>, decltype([](int *, size_t) noexcept { return true; })>);

TEST(vector_overwrite, empty_storage_still_invokes_writer_once) {
    wjr::vector<int> v;
    int calls = 0;
    auto op = [&](int *, size_t n) noexcept {
        ++calls;
        EXPECT_EQ(n, 0u);
        return 0;
    };
    EXPECT_EQ(v.overwrite_buffer(op), 0u);
    EXPECT_EQ(v.append_and_overwrite(0, op), 0u);
    EXPECT_EQ(calls, 2);
    EXPECT_EQ(v.capacity(), 0u);
}

template <typename V>
void check_buffer(V &v) {
    v.push_back(9);
    auto *const ptr = v.data();
    const auto cap = v.capacity();
    ASSERT_GE(cap, 4u);
    EXPECT_EQ(v.overwrite_buffer([=](auto *dst, size_t n) noexcept {
        EXPECT_EQ(dst, ptr);
        EXPECT_EQ(n, cap);
        dst[0] = 1;
        dst[n - 1] = 99;
        return 1u;
    }),
              1u);
    ASSERT_EQ(v.size(), 1u);
    EXPECT_EQ(v.append_and_overwrite(2,
                                     [=](auto *dst, size_t n) noexcept {
                                         EXPECT_EQ(dst, ptr + 1);
                                         EXPECT_EQ(n, 2u);
                                         dst[0] = 2;
                                         dst[1] = 3;
                                         return 2;
                                     }),
              2u);
    EXPECT_EQ(v.append_and_overwrite(1, empty_write), 0u);
    ASSERT_EQ(v.size(), 3u);
    EXPECT_EQ(v[0], 1);
    EXPECT_EQ(v[1], 2);
    EXPECT_EQ(v[2], 3);
    EXPECT_EQ(v.overwrite_buffer(empty_write), 0u);
    EXPECT_TRUE(v.empty());
    EXPECT_EQ(v.data(), ptr);
    EXPECT_EQ(v.capacity(), cap);
}

TEST(vector_overwrite, only_publishes_written_prefix) {
    wjr::vector<int> v;
    v.reserve(4);
    check_buffer(v);
    wjr::small_vector<int, 4> small;
    check_buffer(small);
    wjr::inplace_vector<int, 4> local;
    check_buffer(local);
    wjr::fixed_vector<int> fixed(4, wjr::in_place_reserve);
    check_buffer(fixed);
}

TEST(vector_overwrite, growth_preserves_prefix_and_limits_writer) {
    wjr::small_vector<char, 2> v{'a', 'b'};
    const auto written = v.append_and_overwrite(3, [](char *out, size_t n) noexcept {
        EXPECT_EQ(n, 3u);
        out[0] = 'c';
        return 1;
    });
    EXPECT_EQ(written, 1u);
    EXPECT_EQ(std::string(v.data(), v.size()), "abc");
    const auto full = v.overwrite_buffer([](char *out, size_t n) noexcept {
        std::fill_n(out, n, 'x');
        return n;
    });
    EXPECT_EQ(full, v.capacity());
    EXPECT_EQ(v.size(), full);
    EXPECT_EQ(v.back(), 'x');
}

#if !defined(WJR_DISABLE_EXCEPTIONS)
TEST(vector_overwrite, invalid_bound_fails_before_writing) {
    bool called = false;
    auto op = [&](int *, size_t) noexcept {
        called = true;
        return 0;
    };
    wjr::vector<int> v{1};
    const auto *ptr = v.data();
    EXPECT_THROW(v.append_and_overwrite(std::numeric_limits<size_t>::max(), op), std::length_error);
    EXPECT_EQ(v.data(), ptr);
    EXPECT_EQ(v.size(), 1u);
    EXPECT_EQ(v.front(), 1);
    wjr::inplace_vector<int, 1> local;
    EXPECT_THROW(local.append_and_overwrite(2, op), std::length_error);
    wjr::fixed_vector<int> fixed(1, wjr::in_place_reserve);
    EXPECT_THROW(fixed.append_and_overwrite(fixed.capacity() + 1, op), std::length_error);
    EXPECT_FALSE(called);
}
#endif

} // namespace
