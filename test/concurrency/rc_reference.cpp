#include <type_traits>
#include <utility>

#include <gtest/gtest.h>

#include <wjr/concurrency/RCReference.hpp>

namespace {

struct counted {
    int references = 0;
    int acquires = 0;
    int releases = 0;

    void add_ref() noexcept {
        ++references;
        ++acquires;
    }

    void drop_ref() noexcept {
        --references;
        ++releases;
    }
};

struct acquire_error {};

struct throwing_acquire : counted {
    bool fail = false;

    void add_ref() {
#if !defined(WJR_DISABLE_EXCEPTIONS)
        if (fail) {
            throw acquire_error{};
        }
#endif
        counted::add_ref();
    }
};

using handle = wjr::RCReference<counted>;
using throwing_handle = wjr::RCReference<throwing_acquire>;

static_assert(std::is_nothrow_copy_constructible_v<handle>);
static_assert(std::is_nothrow_copy_assignable_v<handle>);
static_assert(std::is_nothrow_constructible_v<handle, counted *, bool>);
static_assert(noexcept(std::declval<handle &>().reset(nullptr, false)));
static_assert(!std::is_nothrow_copy_constructible_v<throwing_handle>);
static_assert(!std::is_nothrow_copy_assignable_v<throwing_handle>);
static_assert(!std::is_nothrow_constructible_v<throwing_handle, throwing_acquire *, bool>);
static_assert(!noexcept(std::declval<throwing_handle &>().reset(nullptr, false)));
static_assert(std::is_nothrow_move_constructible_v<throwing_handle>);
static_assert(std::is_nothrow_move_assignable_v<throwing_handle>);
static_assert(std::is_nothrow_destructible_v<throwing_handle>);

struct forward_declared;
struct owner {
    wjr::RCReference<forward_declared> ref;
};
struct forward_declared : counted {};
static_assert(std::is_nothrow_destructible_v<owner>);

TEST(rc_reference, copy_and_reset_acquire_only_for_a_different_handle) {
    counted first, second;
    {
        handle original(&first, true);
        handle copy(original);
        EXPECT_EQ(first.references, 2);
        EXPECT_EQ(first.acquires, 2);

        copy = original;
        copy.reset(&first, true);
        EXPECT_EQ(first.acquires, 2);
        EXPECT_EQ(first.releases, 0);

        copy.reset(&second, true);
        EXPECT_EQ(first.references, 1);
        EXPECT_EQ(first.releases, 1);
        EXPECT_EQ(second.references, 1);
        EXPECT_EQ(second.acquires, 1);

        copy = original;
        EXPECT_EQ(first.references, 2);
        EXPECT_EQ(first.acquires, 3);
        EXPECT_EQ(second.references, 0);
        EXPECT_EQ(second.releases, 1);
    }
    EXPECT_EQ(first.references, 0);
    EXPECT_EQ(first.releases, 3);
}

TEST(rc_reference, move_adopt_and_detach_transfer_a_reference) {
    owner empty;
    EXPECT_FALSE(empty.ref);
    empty.ref.reset(nullptr, true);
    EXPECT_EQ(empty.ref.detach(), nullptr);

    counted first{.references = 1};
    counted second{.references = 1};
    handle original(&first, false);
    handle moved(std::move(original));
    EXPECT_FALSE(original);
    EXPECT_EQ(moved.get(), &first);

    handle destination(&second, false);
    destination = std::move(moved);
    EXPECT_FALSE(moved);
    EXPECT_EQ(destination.get(), &first);
    EXPECT_EQ(second.references, 0);
    EXPECT_EQ(second.releases, 1);

    auto &self = destination;
    destination = std::move(self);
    EXPECT_EQ(destination.get(), &first);
    EXPECT_EQ(first.acquires, 0);
    EXPECT_EQ(first.releases, 0);

    handle alias(&first, true);
    destination = std::move(alias);
    EXPECT_EQ(alias.get(), &first);
    EXPECT_EQ(destination.get(), &first);
    EXPECT_EQ(first.references, 2);
    EXPECT_EQ(first.acquires, 1);
    EXPECT_EQ(first.releases, 0);

    auto *detached = destination.detach();
    EXPECT_FALSE(destination);
    ASSERT_EQ(detached, &first);
    EXPECT_EQ(first.references, 2);

    alias = std::move(destination);
    EXPECT_FALSE(alias);
    EXPECT_FALSE(destination);
    EXPECT_EQ(first.references, 1);
    EXPECT_EQ(first.releases, 1);

    detached->drop_ref();
    EXPECT_EQ(first.references, 0);
    EXPECT_EQ(first.releases, 2);
}

#if !defined(WJR_DISABLE_EXCEPTIONS)
TEST(rc_reference, failed_acquire_preserves_both_owners) {
    throwing_acquire first, second;
    {
        throwing_handle destination(&first, true);
        throwing_handle source(&second, true);
        second.fail = true;

        EXPECT_THROW(static_cast<void>(throwing_handle(source)), acquire_error);
        EXPECT_THROW(destination = source, acquire_error);
        EXPECT_THROW(destination.reset(&second, true), acquire_error);
        EXPECT_EQ(destination.get(), &first);
        EXPECT_EQ(source.get(), &second);
        EXPECT_EQ(first.references, 1);
        EXPECT_EQ(second.references, 1);
        EXPECT_EQ(first.releases, 0);
        EXPECT_EQ(second.acquires, 1);

        destination = std::move(source);
        EXPECT_FALSE(source);
        EXPECT_EQ(destination.get(), &second);
        EXPECT_EQ(first.references, 0);
        EXPECT_EQ(first.releases, 1);
        EXPECT_EQ(second.acquires, 1);
    }
    EXPECT_EQ(second.references, 0);
    EXPECT_EQ(second.releases, 1);
}
#endif

} // namespace
