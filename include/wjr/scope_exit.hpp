/**
 * @file scope_exit.hpp
 * @brief Scope-bound cleanup with explicit cancellation.
 */

#ifndef WJR_SCOPE_EXIT_HPP_INCLUDED
#define WJR_SCOPE_EXIT_HPP_INCLUDED

#include <memory>
#include <type_traits>
#include <utility>

#include <wjr/config/attribute.hpp>

namespace wjr {

namespace detail {

/**
 * @brief Run a compile-time action on a borrowed object at scope exit.
 * @details The target pointer doubles as the active flag. No callable or extra
 * flag is stored. Moving the guard transfers its obligation.
 * @pre The target must remain alive until cleanup or release.
 */
template <typename T, auto Action>
requires((std::is_object_v<T> || std::is_function_v<T>) &&
         requires(T &target) {
             { Action(target) } noexcept;
         })
class [[nodiscard]] scope_exit_for {
public:
    constexpr explicit scope_exit_for(T &target) noexcept : m_target(std::addressof(target)) {}
    scope_exit_for(T &&)
    requires std::is_object_v<T>
    = delete;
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

} // namespace detail

/**
 * @brief Run an action on scope exit unless released (N4948 [scopeguard.exit]).
 * @details Deduction stores by value. An explicit lvalue reference borrows the action.
 * If initialization fails the original action runs before the exception propagates.
 * @pre Calling the action as an lvalue must be valid and must not throw.
 * Borrowed objects must remain alive until cleanup.
 * @note This C++20 extension restricts reference binding to compatible lvalues and
 * requires a usable lvalue fallback for potentially throwing moves.
 * @details Constant overhead beyond the action itself. No guard allocation.
 */
template <typename F>
requires(!std::is_rvalue_reference_v<F> && std::is_invocable_v<F &> &&
         std::is_nothrow_destructible_v<F>)
class [[nodiscard]] scope_exit {
    // A potentially throwing move could leave the source unable to clean up.
    template <typename Fn>
    static constexpr decltype(auto) _select(Fn &action) noexcept {
        if constexpr (std::is_nothrow_constructible_v<F, Fn &&>)
            return std::forward<Fn>(action);
        else
            return (action);
    }

    static constexpr decltype(auto) _transfer(F &action) noexcept {
        if constexpr (std::is_reference_v<F>)
            return (action);
        else
            return std::move_if_noexcept(action);
    }

    // Keep the original action armed until the stored action is fully constructed.
    template <typename Arg, typename Rollback>
    constexpr scope_exit(Arg &&arg,
                         Rollback &&rollback) noexcept(std::is_nothrow_constructible_v<F, Arg &&>)
        : m_action(std::forward<Arg>(arg)) {
        rollback.release();
    }

public:
    template <typename Fn>
    requires(!std::is_same_v<std::remove_cvref_t<Fn>, scope_exit> && std::is_invocable_v<Fn &> &&
             std::is_constructible_v<F, Fn &&> &&
             (std::is_nothrow_constructible_v<F, Fn &&> || std::is_constructible_v<F, Fn &>) &&
             (!std::is_reference_v<F> ||
              (std::is_lvalue_reference_v<Fn> &&
               std::is_convertible_v<std::remove_reference_t<Fn> *, std::remove_reference_t<F> *>)))
    constexpr explicit scope_exit(Fn &&action) noexcept(std::is_nothrow_constructible_v<F, Fn &&> ||
                                                        std::is_nothrow_constructible_v<F, Fn &>)
        : scope_exit(
              _select<Fn>(action),
              detail::scope_exit_for<std::remove_reference_t<Fn>, [](auto &fn) noexcept { fn(); }>(
                  action)) {}

    scope_exit(const scope_exit &) = delete;
    scope_exit &operator=(const scope_exit &) = delete;
    scope_exit &operator=(scope_exit &&) = delete;

    /// @brief Transfer cleanup, copying when moving the action could throw.
    /// @throws Any exception from copying. The source then retains responsibility.
    constexpr scope_exit(scope_exit &&other) noexcept(std::is_nothrow_move_constructible_v<F> ||
                                                      std::is_nothrow_copy_constructible_v<F>)
    requires(std::is_nothrow_move_constructible_v<F> || std::is_copy_constructible_v<F>)
        : m_action(_transfer(other.m_action)), m_active(other.m_active) {
        other.release();
    }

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

} // namespace wjr

#endif // WJR_SCOPE_EXIT_HPP_INCLUDED
