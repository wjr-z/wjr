#include <wjr/scope_exit.hpp>

#include <array>
#include <memory>
#include <type_traits>
#include <utility>

#include <gtest/gtest.h>

namespace {

struct cleanup {
    int &calls;
    constexpr void operator()() & noexcept { ++calls; }
};

using guard = wjr::scope_exit<cleanup>;
static_assert(!std::is_copy_constructible_v<guard>);
static_assert(!std::is_move_assignable_v<guard>);
static_assert(std::is_nothrow_move_constructible_v<guard>);
static_assert(std::is_nothrow_destructible_v<guard>);

template <typename F>
concept can_guard = requires(F &&f) { wjr::scope_exit(std::forward<F>(f)); };

struct throws_on_copy {
    throws_on_copy(const throws_on_copy &) noexcept(false);
    throws_on_copy(throws_on_copy &&) noexcept = default;
    void operator()() noexcept {}
};
static_assert(!can_guard<throws_on_copy &>);
static_assert(can_guard<throws_on_copy>);
static_assert(!can_guard<decltype([] {})>);
static_assert(!can_guard<decltype([](int) noexcept {})>);
static_assert(can_guard<cleanup &>);

constexpr bool check_transfer() {
    int calls = 0;
    {
        wjr::scope_exit first(cleanup{calls});
        auto second = std::move(first);
        first.release();
        if (calls != 0)
            return false;
    }
    {
        wjr::scope_exit first(cleanup{calls});
        first.release();
        first.release();
        auto second = std::move(first);
    }
    return calls == 1;
}
static_assert(check_transfer());

constexpr void increment(int &value) noexcept { ++value; }
using bound_guard = wjr::scope_exit_for<int, increment>;
static_assert(sizeof(bound_guard) == sizeof(int *));
static_assert(!std::is_copy_constructible_v<bound_guard>);
static_assert(!std::is_move_assignable_v<bound_guard>);
static_assert(!std::is_constructible_v<bound_guard, int &&>);

template <auto Action>
concept can_bind = requires { typename wjr::scope_exit_for<int, Action>; };
static_assert(!can_bind<[](int &) {}>);
static_assert(!can_bind<[]() noexcept {}>);

constexpr bool check_bound_transfer() {
    int calls = 0;
    {
        bound_guard first(calls);
        auto second = std::move(first);
        if (calls != 0)
            return false;
    }
    {
        bound_guard first(calls);
        first.release();
        auto second = std::move(first);
        second.release();
    }
    return calls == 1;
}
static_assert(check_bound_transfer());

TEST(scope_exit, bound_action_has_one_owner) {
    EXPECT_TRUE(check_bound_transfer());
    struct resource {
        int value = 0;
        resource *operator&() = delete;
    } object;
    {
        wjr::scope_exit_for<resource, [](resource &r) noexcept { ++r.value; }> guard(object);
    }
    EXPECT_EQ(object.value, 1);
}

TEST(scope_exit, transfer_and_release) { EXPECT_TRUE(check_transfer()); }

TEST(scope_exit, owns_move_only_cleanup_on_early_return) {
    int result = 0;
    const auto run = [&](bool commit) {
        wjr::scope_exit rollback(
            [&, value = std::make_unique<int>(42)]() noexcept { result = *value; });
        if (!commit)
            return;
        rollback.release();
    };
    run(true);
    EXPECT_EQ(result, 0);
    run(false);
    EXPECT_EQ(result, 42);
}

TEST(scope_exit, nested_actions_run_in_reverse_order) {
    std::array<int, 2> order{};
    size_t cursor = 0;
    {
        wjr::scope_exit first([&]() noexcept { order[cursor++] = 1; });
        wjr::scope_exit second([&]() noexcept { order[cursor++] = 2; });
    }
    EXPECT_EQ(order, (std::array{2, 1}));
}

#if !defined(WJR_DISABLE_EXCEPTIONS)
TEST(scope_exit, unwinding_runs_transferred_action_once) {
    int calls = 0;
    const auto fail = [&] {
        wjr::scope_exit first(cleanup{calls});
        auto second = std::move(first);
        throw 1;
    };
    EXPECT_THROW(fail(), int);
    EXPECT_EQ(calls, 1);
}
#endif

} // namespace
