/**
 * @file scope_exit.hpp
 * @brief Scope-bound cleanup with explicit cancellation.
 */

#ifndef WJR_SCOPE_EXIT_HPP__
#define WJR_SCOPE_EXIT_HPP__

#include <memory>
#include <type_traits>
#include <utility>

#include <wjr/config/attribute.hpp>

namespace wjr {

/**
 * @brief Own a cleanup action and call it once on scope exit unless released.
 * @details The action is stored by value, invoked as an lvalue and must not throw.
 * Construction must be nonthrowing so installing a guard cannot lose cleanup.
 * Moving an armed guard transfers responsibility to the destination.
 * @pre The action must remain valid until invocation. Borrowed objects must outlive it.
 */
template <typename F>
requires(std::is_object_v<F> && std::is_nothrow_invocable_v<F &> &&
         std::is_nothrow_destructible_v<F>)
class [[nodiscard]] scope_exit {
public:
    template <typename Fn>
    requires(std::is_same_v<std::decay_t<Fn>, F> && std::is_nothrow_constructible_v<F, Fn &&>)
    constexpr explicit scope_exit(Fn &&action) noexcept : m_action(std::forward<Fn>(action)) {}

    scope_exit(const scope_exit &) = delete;
    scope_exit &operator=(const scope_exit &) = delete;
    scope_exit &operator=(scope_exit &&) = delete;

    constexpr scope_exit(scope_exit &&other) noexcept
    requires std::is_nothrow_move_constructible_v<F>
        : m_action(std::move(other.m_action)), m_active(std::exchange(other.m_active, false)) {}

    constexpr ~scope_exit() noexcept {
        if (m_active)
            m_action();
    }

    /// @brief Cancel cleanup. Repeated calls have no effect.
    constexpr void release() noexcept { m_active = false; }

private:
    WJR_NO_UNIQUE_ADDRESS F m_action;
    bool m_active = true;
};

template <typename F>
scope_exit(F &&) -> scope_exit<std::decay_t<F>>;

/**
 * @brief Run a compile-time action on a borrowed object at scope exit.
 * @details The target pointer doubles as the active flag. No callable or extra
 * flag is stored. Moving the guard transfers its obligation.
 * @pre The target must remain alive until cleanup or release.
 */
template <typename T, auto Action>
requires(std::is_object_v<T> &&
         requires(T &target) {
             { Action(target) } noexcept;
         })
class [[nodiscard]] scope_exit_for {
public:
    constexpr explicit scope_exit_for(T &target) noexcept : m_target(std::addressof(target)) {}
    scope_exit_for(T &&) = delete;
    scope_exit_for(const scope_exit_for &) = delete;
    scope_exit_for &operator=(const scope_exit_for &) = delete;
    scope_exit_for &operator=(scope_exit_for &&) = delete;

    constexpr scope_exit_for(scope_exit_for &&other) noexcept
        : m_target(std::exchange(other.m_target, nullptr)) {}

    constexpr ~scope_exit_for() noexcept {
        if (m_target != nullptr)
            Action(*m_target);
    }

    /// @brief Cancel cleanup without touching the borrowed object.
    constexpr void release() noexcept { m_target = nullptr; }

private:
    T *m_target;
};

} // namespace wjr

#endif // WJR_SCOPE_EXIT_HPP__
