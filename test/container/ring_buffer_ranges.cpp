#include <array>
#include <limits>
#include <memory>
#include <ranges>
#include <span>
#include <sstream>
#include <stdexcept>
#include <vector>

#include <gtest/gtest.h>

#include <wjr/container/ring_buffer.hpp>

namespace {

struct allocation_counts {
    size_t allocations = 0;
    size_t deallocations = 0;
};

template <typename T>
struct range_allocator {
    using value_type = T;
    allocation_counts *counts;

    explicit range_allocator(allocation_counts &state) noexcept : counts(&state) {}
    template <typename U>
    range_allocator(const range_allocator<U> &other) noexcept : counts(other.counts) {}
    T *allocate(size_t n) {
        auto *result = std::allocator<T>{}.allocate(n);
        ++counts->allocations;
        return result;
    }
    void deallocate(T *ptr, size_t n) noexcept {
        ++counts->deallocations;
        std::allocator<T>{}.deallocate(ptr, n);
    }
    template <typename U>
    bool operator==(const range_allocator<U> &other) const noexcept {
        return counts == other.counts;
    }
};

struct range_value {
    inline static int live = 0;
    int value;
    explicit range_value(int n) : value(n) { ++live; }
    range_value(const range_value &other) : value(other.value) { ++live; }
    range_value(range_value &&other) noexcept : value(other.value) { ++live; }
    range_value &operator=(const range_value &) = default;
    range_value &operator=(range_value &&) = default;
    ~range_value() { --live; }
};

using queue = wjr::ring_buffer<int>;
static_assert(std::ranges::random_access_range<queue>);
static_assert(std::ranges::random_access_range<const queue>);
static_assert(std::sortable<queue::iterator>);
static_assert(std::is_trivially_copyable_v<queue::iterator>);
static_assert(sizeof(queue::iterator) == 2 * sizeof(void *));
static_assert(!std::indirectly_writable<queue::const_iterator, int>);
static_assert(std::constructible_from<queue, wjr::from_range_t, std::array<int, 3> &>);
static_assert(!std::constructible_from<queue, wjr::from_range_t, std::array<void *, 3> &>);

TEST(ring_buffer_ranges, sized_noncommon_construction_allocates_once) {
    int values[] = {3, 4, 5, 6, 7};
    auto range = std::ranges::subrange(std::counted_iterator(values, 5), std::default_sentinel);
    static_assert(!std::ranges::common_range<decltype(range)>);
    allocation_counts counts;
    {
        wjr::ring_buffer<int, range_allocator<int>> result(wjr::from_range, range,
                                                           range_allocator<int>(counts));
        EXPECT_TRUE(std::ranges::equal(result, values));
        EXPECT_EQ(counts.allocations, 1);
        EXPECT_EQ(result.get_allocator().counts, &counts);
    }
    EXPECT_EQ(counts.allocations, counts.deallocations);
}

TEST(ring_buffer_ranges, single_pass_stream_and_move_only_values) {
    std::istringstream input("2 3 5 7 11");
    auto stream = std::ranges::istream_view<int>(input);
    queue result(wjr::from_range, stream);
    EXPECT_TRUE(std::ranges::equal(result, std::array{2, 3, 5, 7, 11}));
    EXPECT_TRUE(input.eof());

    std::array<std::unique_ptr<int>, 3> source;
    for (size_t i = 0; i < source.size(); ++i) {
        source[i] = std::make_unique<int>(static_cast<int>(i + 10));
    }
    auto moving = std::ranges::subrange(std::make_move_iterator(source.begin()),
                                        std::make_move_iterator(source.end()));
    wjr::ring_buffer<std::unique_ptr<int>> moved(wjr::from_range, moving);
    EXPECT_EQ(*moved[0], 10);
    EXPECT_EQ(*moved[2], 12);
    EXPECT_TRUE(std::ranges::all_of(source, [](const auto &value) { return !value; }));
}

TEST(ring_buffer_ranges, append_wrap_and_assign_reuse_storage) {
    queue result;
    result.reserve(8);
    result.append_range(std::views::iota(0, 6));
    for (int i = 0; i < 4; ++i) {
        result.pop_front();
    }
    auto *storage = result.data();
    result.append_range(std::array{6, 7, 8, 9, 10});
    EXPECT_EQ(result.data(), storage);
    EXPECT_TRUE(std::ranges::equal(result, std::array{4, 5, 6, 7, 8, 9, 10}));
    EXPECT_FALSE(result.array_two().empty());

    int values[] = {40, 41, 42};
    auto range = std::ranges::subrange(std::counted_iterator(values, 3), std::default_sentinel);
    result.assign_range(range);
    EXPECT_EQ(result.data(), storage);
    EXPECT_TRUE(std::ranges::equal(result, values));
    std::istringstream input("1 2 3 4 5 6 7 8 9");
    result.assign_range(std::ranges::istream_view<int>(input));
    EXPECT_TRUE(std::ranges::equal(result, std::views::iota(1, 10)));
    result.assign_range(std::array<int, 0>{});
    EXPECT_TRUE(result.empty());
}

// Keep construction and the test's catch in different frames. Clang 18 on Windows
// otherwise traps when unwinding the inlined constructor under ASan.
template <typename Range>
WJR_NOINLINE void construct_from_range(Range &input, allocation_counts &counts) {
    using owned = wjr::ring_buffer<range_value, range_allocator<range_value>>;
    (void)owned(wjr::from_range, input, range_allocator<range_value>(counts));
}

TEST(ring_buffer_ranges, partial_append_and_failed_construction_cleanup) {
    for (bool single_pass : {false, true}) {
        allocation_counts counts;
        auto convert = [](int value) -> range_value {
            if (value == 3) {
                throw std::runtime_error("source failed");
            }
            return range_value(value);
        };
        {
            if (single_pass) {
                std::istringstream input("0 1 2 3 4");
                auto range = std::ranges::istream_view<int>(input) | std::views::transform(convert);
                EXPECT_THROW(construct_from_range(range, counts), std::runtime_error);
            } else {
                auto range = std::views::iota(0, 5) | std::views::transform(convert);
                EXPECT_THROW(construct_from_range(range, counts), std::runtime_error);
            }
        }
        EXPECT_EQ(range_value::live, 0);
        EXPECT_EQ(counts.allocations, counts.deallocations);
    }

    queue result;
    result.push_back(20);
    auto throwing = std::views::iota(0, 5) | std::views::transform([](int value) {
                        if (value == 3) {
                            throw std::runtime_error("append failed");
                        }
                        return value;
                    });
    EXPECT_THROW(result.append_range(throwing), std::runtime_error);
    EXPECT_TRUE(std::ranges::equal(result, std::array{20, 0, 1, 2}));
}

TEST(ring_buffer_ranges, sized_append_rejects_overflow_before_consuming_input) {
    wjr::ring_buffer<size_t> result;
    result.push_back(7);
    auto huge = std::views::iota(size_t(0), std::numeric_limits<size_t>::max());
    EXPECT_THROW(result.append_range(huge), std::length_error);
    EXPECT_EQ(result.size(), 1);
    EXPECT_EQ(result.front(), 7);
}

TEST(ring_buffer_ranges, bulk_append_and_consume_all_wrap_positions) {
    const std::array source{10, 11, 12, 13, 14, 15, 16, 17};
    const std::span<const int> input(source);
    allocation_counts counts;
    using buffer = wjr::ring_buffer<int, range_allocator<int>>;
    buffer empty{range_allocator<int>(counts)};
    empty.consume(0);
    empty.append_range(input.first(0));
    EXPECT_EQ(counts.allocations, 0);
    for (size_t offset = 0; offset < input.size(); ++offset) {
        for (size_t n = 0; n <= input.size(); ++n) {
            for (size_t removed = 0; removed <= n; ++removed) {
                buffer q(input.size(), wjr::in_place_reserve, range_allocator<int>(counts));
                const auto allocations = counts.allocations;
                q.append_range(input.first(offset));
                q.consume(offset);
                q.append_range(input.first(n));
                EXPECT_EQ(q.full(), n == input.size());
                EXPECT_TRUE(std::ranges::equal(q, input.first(n)));
                q.consume(removed);
                EXPECT_TRUE(std::ranges::equal(q, input.subspan(removed, n - removed)));
                q.append_range(input.first(removed));
                EXPECT_EQ(q.size(), n);
                for (size_t i = 0; i < n; ++i) {
                    EXPECT_EQ(q[i], input[(i + removed) % n]);
                }
                EXPECT_EQ(counts.allocations, allocations);
            }
        }
    }
    EXPECT_EQ(counts.allocations, counts.deallocations);
}

TEST(ring_buffer_ranges, bulk_append_grows_wrapped_queue_and_accepts_fixed_storage) {
    queue q(4, wjr::in_place_reserve);
    q.append_range(std::array{1, 2, 3, 4});
    q.consume(2);
    q.append_range(std::array{5, 6});
    q.append_range(std::array{7, 8, 9});
    EXPECT_TRUE(std::ranges::equal(q, std::views::iota(3, 10)));
    wjr::fixed_ring_buffer<int> fixed(4, wjr::in_place_reserve);
    fixed.append_range(std::array{1, 2, 3});
    fixed.consume(2);
    fixed.append_range(std::array{4, 5, 6});
    EXPECT_TRUE(std::ranges::equal(fixed, std::views::iota(3, 7)));
    fixed.consume(fixed.size());
    EXPECT_TRUE(fixed.empty());
}

struct hook_allocator : range_allocator<int> {
    using range_allocator<int>::range_allocator;
    template <typename>
    struct rebind {
        using other = hook_allocator;
    };
    int constructions = 0;
    std::vector<int> destroyed;

    void construct(int *p, int value) {
        if (value == 7) {
            throw std::runtime_error("construction failed");
        }
        ++constructions;
        std::construct_at(p, value);
    }
    void destroy(int *p) noexcept {
        destroyed.push_back(*p);
        std::destroy_at(p);
    }
};

TEST(ring_buffer_ranges, bulk_operations_preserve_allocator_hooks_and_partial_append) {
    allocation_counts counts;
    wjr::ring_buffer<int, hook_allocator> q(5, wjr::in_place_reserve, hook_allocator(counts));
    auto &alloc = q.get_allocator();
    alloc.destroyed.reserve(6);
    q.append_range(std::array{1, 2, 3, 4});
    q.consume(3);
    EXPECT_THROW(q.append_range(std::array{5, 6, 7}), std::runtime_error);
    EXPECT_EQ(alloc.constructions, 6);
    EXPECT_TRUE(std::ranges::equal(q, std::array{4, 5, 6}));
    q.consume(3);
    EXPECT_TRUE(std::ranges::equal(alloc.destroyed, std::views::iota(1, 7)));
    EXPECT_TRUE(q.empty());
}

TEST(ring_buffer_ranges, contiguous_source_with_throwing_iteration_still_uses_iterator) {
    struct throwing_range {
        int values[3]{1, 2, 3};
        int *data() noexcept { return values; }
        size_t size() const noexcept { return 3; }
        int *begin() { throw std::runtime_error("begin"); }
        int *end() noexcept { return values + 3; }
    };
    static_assert(std::ranges::contiguous_range<throwing_range>);
    queue q;
    EXPECT_THROW(q.append_range(throwing_range{}), std::runtime_error);
    EXPECT_TRUE(q.empty());
}

TEST(ring_buffer_ranges, consume_destroys_only_the_live_prefix) {
    wjr::ring_buffer<range_value> q(4, wjr::in_place_reserve);
    for (int i = 0; i < 4; ++i) {
        q.emplace_back(i);
    }
    q.consume(3);
    EXPECT_EQ(range_value::live, 1);
    q.emplace_back(4);
    q.emplace_back(5);
    q.consume(2);
    ASSERT_EQ(range_value::live, 1);
    EXPECT_EQ(q.front().value, 5);
    q.consume(1);
    EXPECT_EQ(range_value::live, 0);
}

TEST(ring_buffer_ranges, random_access_ordering_and_algorithms_across_wrap) {
    queue::iterator singular{};
    queue::iterator other{};
    EXPECT_EQ(singular, other);
    queue result;
    EXPECT_EQ(result.end() - result.begin(), 0);
    EXPECT_EQ(result.begin() <=> result.end(), std::strong_ordering::equal);
    result.reserve(8);
    EXPECT_EQ(result.end() - result.begin(), 0);
    EXPECT_EQ(result.begin() <=> result.end(), std::strong_ordering::equal);
    result.append_range(std::array{0, 1, 2, 3, 8, 6});
    for (int i = 0; i < 4; ++i) {
        result.pop_front();
    }
    result.append_range(std::array{4, 2, 7, 5, 3});
    ASSERT_FALSE(result.array_two().empty());
    for (size_t i = 0; i <= result.size(); ++i) {
        auto position = result.begin() + static_cast<ptrdiff_t>(i);
        EXPECT_EQ(position - result.begin(), static_cast<ptrdiff_t>(i));
        EXPECT_EQ(position == result.end(), i == result.size());
        EXPECT_EQ(position < result.end(), i < result.size());
        EXPECT_EQ(result.cbegin() <= position, true);
    }
    std::ranges::sort(result);
    EXPECT_TRUE(std::ranges::equal(result, std::array{2, 3, 4, 5, 6, 7, 8}));
    std::ranges::reverse(result);
    EXPECT_TRUE(std::ranges::equal(result, std::array{8, 7, 6, 5, 4, 3, 2}));
}

} // namespace
