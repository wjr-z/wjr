#ifndef WJR_MEMORY_UNINITIALIZED_HPP__
#define WJR_MEMORY_UNINITIALIZED_HPP__

/**
 * @file uninitialized.hpp
 * @brief The header file for uninitialized memory operations using allocator.
 *
 * @version 0.0.1
 * @date 2024-03-18
 *
 */

#include <concepts>
#include <memory>

#include <wjr/crtp/class_base.hpp>
#include <wjr/crtp/trivially_allocator_base.hpp>
#include <wjr/memory/detail.hpp>

namespace wjr {

namespace lifetime_detail {

/** @brief Preserve storage construction admission, including throwing destruction. */
template <typename T, typename... Args>
concept constructible_from = std::is_constructible_v<T, Args...>;

} // namespace lifetime_detail

template <typename T, typename... Args>
WJR_CONSTEXPR20 void
construct_at(T *ptr, Args &&...args) noexcept(std::is_nothrow_constructible_v<T, Args...>) {
    if constexpr (!std::is_array_v<T> &&
                  requires { std::construct_at(ptr, std::forward<Args>(args)...); }) {
        (void)std::construct_at(ptr, std::forward<Args>(args)...);
    } else {
        /// @note Keep arrays, cv-qualified objects, and WJR-only constructors on this path.
        ::new (wjr::voidify(ptr)) T(std::forward<Args>(args)...);
    }
}

template <typename T>
requires(!lifetime_detail::constructible_from<T, default_construct_t>)
WJR_CONSTEXPR20 void
construct_at(T *ptr, default_construct_t) noexcept(std::is_nothrow_default_constructible_v<T>) {
    ::new (wjr::voidify(ptr)) T;
}

namespace lifetime_detail {
template <typename Iter, typename Alloc, typename... Args>
inline constexpr bool nothrow_construct_using_allocator = [] {
    if constexpr (is_trivially_allocator_construct_v<Alloc, iterator_value_t<Iter>, Args...>) {
        return noexcept(
            wjr::construct_at(wjr::to_address(std::declval<Iter &>()), std::declval<Args>()...));
    } else {
        return noexcept(std::allocator_traits<Alloc>::construct(
            std::declval<Alloc &>(), wjr::to_address(std::declval<Iter &>()),
            std::declval<Args>()...));
    }
}();
} // namespace lifetime_detail

template <typename Iter, typename Alloc, typename... Args>
WJR_CONSTEXPR20 void
uninitialized_construct_using_allocator(Iter iter, Alloc &alloc, Args &&...args) noexcept(
    lifetime_detail::nothrow_construct_using_allocator<Iter, Alloc, Args...>) {
    if constexpr (is_trivially_allocator_construct_v<Alloc, iterator_value_t<Iter>, Args...>) {
        wjr::construct_at(wjr::to_address(iter), std::forward<Args>(args)...);
    } else {
        std::allocator_traits<Alloc>::construct(alloc, wjr::to_address(iter),
                                                std::forward<Args>(args)...);
    }
}

template <typename Iter, typename Alloc>
WJR_CONSTEXPR20 void uninitialized_construct_using_allocator(Iter iter, Alloc &alloc,
                                                             default_construct_t) noexcept([] {
    if constexpr (is_trivially_allocator_construct_v<Alloc, iterator_value_t<Iter>>) {
        return noexcept(
            wjr::construct_at(wjr::to_address(std::declval<Iter &>()), default_construct));
    } else {
        return noexcept(std::allocator_traits<Alloc>::construct(
            std::declval<Alloc &>(), wjr::to_address(std::declval<Iter &>())));
    }
}()) {
    if constexpr (is_trivially_allocator_construct_v<Alloc, iterator_value_t<Iter>>) {
        wjr::construct_at(wjr::to_address(iter), default_construct);
    } else {
        std::allocator_traits<Alloc>::construct(alloc, wjr::to_address(iter));
    }
}

// Own the progress iterator so rollback does not alias a separate loop cursor.
template <typename Iter, typename Alloc = void>
class _uninitialized_rollback {
public:
    constexpr explicit _uninitialized_rollback(Iter first, Alloc *alloc = nullptr) noexcept
        : m_first(first), m_last(first), m_alloc(alloc) {}

    _uninitialized_rollback(const _uninitialized_rollback &) = delete;
    _uninitialized_rollback &operator=(const _uninitialized_rollback &) = delete;

    constexpr ~_uninitialized_rollback() noexcept {
        if (!m_active)
            return;
        for (; m_first != m_last; ++m_first) {
            if constexpr (std::is_void_v<Alloc>) {
                std::destroy_at(wjr::to_address(m_first));
            } else {
                std::allocator_traits<Alloc>::destroy(*m_alloc, wjr::to_address(m_first));
            }
        }
    }

    constexpr Iter &current() noexcept { return m_last; }

    constexpr void release() noexcept { m_active = false; }

private:
    Iter m_first;
    Iter m_last;
    Alloc *m_alloc;
    bool m_active = true;
};

template <typename Sentinel, typename Iter>
constexpr auto _uninitialized_iter_base(Iter iter) {
    if constexpr (std::is_same_v<Iter, Sentinel>) {
        return wjr::_iter_base(std::move(iter));
    } else {
        return iter;
    }
}

template <typename InputItInit, typename InputItSe, typename OutputIt>
WJR_CONSTEXPR20 OutputIt uninitialized_copy(InputItInit first, InputItSe last, OutputIt dest) {
    auto _dest = wjr::_iter_base(dest);
    if constexpr (std::is_same_v<InputItInit, InputItSe> && is_input_iterator_v<InputItInit>) {
        auto _first = wjr::_iter_base(first);
        auto _last = wjr::_iter_base(last);
        return wjr::_iter_wrap(dest, std::uninitialized_copy(_first, _last, _dest));
    } else {
        _uninitialized_rollback<decltype(_dest)> rollback(_dest);
        auto &_current = rollback.current();
        for (; first != last; ++_current, (void)++first) {
            wjr::construct_at(wjr::to_address(_current), *first);
        }
        rollback.release();
        return wjr::_iter_wrap(dest, _current);
    }
}

template <typename InputItInit, typename InputItSe, typename OutputIt>
WJR_CONSTEXPR20 OutputIt uninitialized_copy_restrict(InputItInit first, InputItSe last,
                                                     OutputIt dest) {
    if constexpr (!std::is_same_v<InputItInit, InputItSe>) {
        return wjr::_iter_wrap(dest, wjr::uninitialized_copy(std::move(first), std::move(last),
                                                             _add_restrict(wjr::_iter_base(dest))));
    } else {
        return wjr::_iter_wrap(dest, wjr::uninitialized_copy(_add_restrict(wjr::_iter_base(first)),
                                                             _add_restrict(wjr::_iter_base(last)),
                                                             _add_restrict(wjr::_iter_base(dest))));
    }
}

template <typename InputIt, typename Size, typename OutputIt>
WJR_CONSTEXPR20 OutputIt uninitialized_copy_n(InputIt first, Size n, OutputIt dest) {
    return wjr::_iter_wrap(
        dest, std::uninitialized_copy_n(wjr::_iter_base(first), n, wjr::_iter_base(dest)));
}

template <typename InputIt, typename Size, typename OutputIt>
WJR_CONSTEXPR20 OutputIt uninitialized_copy_n_restrict(InputIt first, Size n, OutputIt dest) {
    return wjr::_iter_wrap(dest, std::uninitialized_copy_n(_add_restrict(wjr::_iter_base(first)), n,
                                                           _add_restrict(wjr::_iter_base(dest))));
}

template <typename InputItInit, typename InputItSe, typename OutputIt, typename Alloc>
WJR_CONSTEXPR20 OutputIt uninitialized_copy_using_allocator(InputItInit first, InputItSe last,
                                                            OutputIt dest, Alloc &alloc) {
    if constexpr (is_trivially_allocator_construct_v<Alloc, iterator_value_t<OutputIt>,
                                                     iterator_reference_t<InputItInit>> &&
                  is_trivially_allocator_destroy_v<Alloc, iterator_value_t<OutputIt>>) {
        return wjr::uninitialized_copy(std::move(first), std::move(last), dest);
    } else {
        auto _dest = wjr::_iter_base(dest);
        _uninitialized_rollback<decltype(_dest), Alloc> rollback(_dest, &alloc);
        auto &_current = rollback.current();
        for (; first != last; ++_current, (void)++first) {
            std::allocator_traits<Alloc>::construct(alloc, wjr::to_address(_current), *first);
        }
        rollback.release();
        return wjr::_iter_wrap(dest, _current);
    }
}

template <typename InputItInit, typename InputItSe, typename OutputIt, typename Alloc>
WJR_CONSTEXPR20 OutputIt uninitialized_copy_restrict_using_allocator(InputItInit first,
                                                                     InputItSe last, OutputIt dest,
                                                                     Alloc &alloc) {
    if constexpr (!std::is_same_v<InputItInit, InputItSe>) {
        return wjr::_iter_wrap(
            dest, uninitialized_copy_using_allocator(std::move(first), std::move(last),
                                                     _add_restrict(wjr::_iter_base(dest)), alloc));
    } else {
        return wjr::_iter_wrap(
            dest, uninitialized_copy_using_allocator(_add_restrict(wjr::_iter_base(first)),
                                                     _add_restrict(wjr::_iter_base(last)),
                                                     _add_restrict(wjr::_iter_base(dest)), alloc));
    }
}

template <typename InputIt, typename Size, typename OutputIt, typename Alloc>
WJR_CONSTEXPR20 OutputIt uninitialized_copy_n_using_allocator(InputIt first, Size n, OutputIt dest,
                                                              Alloc &alloc) {
    if constexpr (is_trivially_allocator_construct_v<Alloc, iterator_value_t<OutputIt>,
                                                     iterator_reference_t<InputIt>> &&
                  is_trivially_allocator_destroy_v<Alloc, iterator_value_t<OutputIt>>) {
        return wjr::uninitialized_copy_n(first, n, dest);
    } else {
        auto _first = wjr::_iter_base(first);
        auto _dest = wjr::_iter_base(dest);
        _uninitialized_rollback<decltype(_dest), Alloc> rollback(_dest, &alloc);
        auto &_current = rollback.current();
        for (; n > 0; --n, (void)++_current, (void)++_first) {
            std::allocator_traits<Alloc>::construct(alloc, wjr::to_address(_current), *_first);
        }
        rollback.release();
        return wjr::_iter_wrap(dest, _current);
    }
}

template <typename InputIt, typename Size, typename OutputIt, typename Alloc>
WJR_CONSTEXPR20 OutputIt uninitialized_copy_n_restrict_using_allocator(InputIt first, Size n,
                                                                       OutputIt dest,
                                                                       Alloc &alloc) {
    return wjr::_iter_wrap(
        dest, uninitialized_copy_n_using_allocator(_add_restrict(wjr::_iter_base(first)), n,
                                                   _add_restrict(wjr::_iter_base(dest)), alloc));
}

namespace lifetime_detail {

/// @brief Preserve the common-iterator path while adapting a distinct range end.
template <typename Iter, typename Sentinel>
constexpr auto make_move_end(Sentinel last) {
    if constexpr (std::is_same_v<Iter, Sentinel>) {
        return std::make_move_iterator(std::move(last));
    } else {
        return std::move_sentinel<Sentinel>(std::move(last));
    }
}

} // namespace lifetime_detail

template <typename InputItInit, typename InputItSe, typename OutputIt>
WJR_CONSTEXPR20 OutputIt uninitialized_move(InputItInit first, InputItSe last, OutputIt dest) {
    return wjr::uninitialized_copy(std::make_move_iterator(std::move(first)),
                                   lifetime_detail::make_move_end<InputItInit>(std::move(last)),
                                   dest);
}

template <typename InputItInit, typename InputItSe, typename OutputIt>
WJR_CONSTEXPR20 OutputIt uninitialized_move_restrict(InputItInit first, InputItSe last,
                                                     OutputIt dest) {
    return wjr::uninitialized_copy_restrict(
        std::make_move_iterator(std::move(first)),
        lifetime_detail::make_move_end<InputItInit>(std::move(last)), dest);
}

template <typename InputIt, typename Size, typename OutputIt>
WJR_CONSTEXPR20 OutputIt uninitialized_move_n(InputIt first, Size n, OutputIt dest) {
    return wjr::uninitialized_copy_n(std::make_move_iterator(first), n, dest);
}

template <typename InputIt, typename Size, typename OutputIt>
WJR_CONSTEXPR20 OutputIt uninitialized_move_n_restrict(InputIt first, Size n, OutputIt dest) {
    return uninitialized_copy_n_restrict(std::make_move_iterator(first), n, dest);
}

template <typename InputItInit, typename InputItSe, typename OutputIt, typename Alloc>
WJR_CONSTEXPR20 OutputIt uninitialized_move_using_allocator(InputItInit first, InputItSe last,
                                                            OutputIt dest, Alloc &alloc) {
    return wjr::uninitialized_copy_using_allocator(
        std::make_move_iterator(std::move(first)),
        lifetime_detail::make_move_end<InputItInit>(std::move(last)), dest, alloc);
}

template <typename InputItInit, typename InputItSe, typename OutputIt, typename Alloc>
WJR_CONSTEXPR20 OutputIt uninitialized_move_restrict_using_allocator(InputItInit first,
                                                                     InputItSe last, OutputIt dest,
                                                                     Alloc &alloc) {
    return wjr::uninitialized_copy_restrict_using_allocator(
        std::make_move_iterator(std::move(first)),
        lifetime_detail::make_move_end<InputItInit>(std::move(last)), dest, alloc);
}

template <typename InputIt, typename Size, typename OutputIt, typename Alloc>
WJR_CONSTEXPR20 OutputIt uninitialized_move_n_using_allocator(InputIt first, Size n, OutputIt dest,
                                                              Alloc &alloc) {
    return uninitialized_copy_n_using_allocator(std::make_move_iterator(first), n, dest, alloc);
}

template <typename InputIt, typename Size, typename OutputIt, typename Alloc>
WJR_CONSTEXPR20 OutputIt uninitialized_move_n_restrict_using_allocator(InputIt first, Size n,
                                                                       OutputIt dest,
                                                                       Alloc &alloc) {
    return uninitialized_copy_n_restrict_using_allocator(std::make_move_iterator(first), n, dest,
                                                         alloc);
}

template <typename IterInit, typename IterSe>
WJR_CONSTEXPR20 void uninitialized_default_construct(IterInit first, IterSe last) {
    auto _first = _uninitialized_iter_base<IterSe>(std::move(first));
    auto _last = _uninitialized_iter_base<IterInit>(std::move(last));
    if constexpr (std::is_same_v<IterInit, IterSe>) {
        std::uninitialized_default_construct(_first, _last);
    } else {
        _uninitialized_rollback<decltype(_first)> rollback(_first);
        auto &_current = rollback.current();
        for (; _current != _last; ++_current) {
            wjr::construct_at(wjr::to_address(_current), default_construct);
        }
        rollback.release();
    }
}

template <typename IterInit, typename IterSe, typename Alloc>
WJR_CONSTEXPR20 void uninitialized_default_construct_using_allocator(IterInit first, IterSe last,
                                                                     Alloc &alloc) {
    using value_type = iterator_value_t<IterInit>;
    WJR_MAYBE_UNUSED auto _first = _uninitialized_iter_base<IterSe>(std::move(first));
    WJR_MAYBE_UNUSED auto _last = _uninitialized_iter_base<IterInit>(std::move(last));
    if constexpr (is_trivially_allocator_construct_v<Alloc, value_type> &&
                  is_trivially_allocator_destroy_v<Alloc, value_type>) {
        wjr::uninitialized_default_construct(_first, _last);
    } else {
        _uninitialized_rollback<decltype(_first), Alloc> rollback(_first, &alloc);
        auto &_current = rollback.current();
        for (; _current != _last; ++_current) {
            wjr::uninitialized_construct_using_allocator(_current, alloc, default_construct);
        }
        rollback.release();
    }
}

template <typename Iter, typename Size, typename Alloc>
WJR_CONSTEXPR20 void uninitialized_default_construct_n_using_allocator(Iter first, Size n,
                                                                       Alloc &alloc) {
    using value_type = iterator_value_t<Iter>;
    auto _first = wjr::_iter_base(first);
    if constexpr (is_trivially_allocator_construct_v<Alloc, value_type> &&
                  is_trivially_allocator_destroy_v<Alloc, value_type>) {
        std::uninitialized_default_construct_n(_first, n);
    } else {
        _uninitialized_rollback<decltype(_first), Alloc> rollback(_first, &alloc);
        auto &_current = rollback.current();
        for (; n > 0; ++_current, --n) {
            wjr::uninitialized_construct_using_allocator(_current, alloc, default_construct);
        }
        rollback.release();
    }
}

template <typename IterInit, typename InitSe>
WJR_CONSTEXPR20 void uninitialized_value_construct(IterInit first, InitSe last) {
    auto _first = _uninitialized_iter_base<InitSe>(std::move(first));
    auto _last = _uninitialized_iter_base<IterInit>(std::move(last));
    if constexpr (std::is_same_v<IterInit, InitSe>) {
        std::uninitialized_value_construct(_first, _last);
    } else {
        _uninitialized_rollback<decltype(_first)> rollback(_first);
        auto &_current = rollback.current();
        for (; _current != _last; ++_current) {
            wjr::construct_at(wjr::to_address(_current));
        }
        rollback.release();
    }
}

template <typename IterInit, typename InitSe, typename Alloc>
WJR_CONSTEXPR20 void uninitialized_value_construct_using_allocator(IterInit first, InitSe last,
                                                                   Alloc &alloc) {
    auto _first = _uninitialized_iter_base<InitSe>(std::move(first));
    auto _last = _uninitialized_iter_base<IterInit>(std::move(last));
    if constexpr (is_trivially_allocator_construct_v<Alloc, iterator_value_t<IterInit>> &&
                  is_trivially_allocator_destroy_v<Alloc, iterator_value_t<IterInit>>) {
        wjr::uninitialized_value_construct(_first, _last);
    } else {
        _uninitialized_rollback<decltype(_first), Alloc> rollback(_first, &alloc);
        auto &_current = rollback.current();
        for (; _current != _last; ++_current) {
            std::allocator_traits<Alloc>::construct(alloc, wjr::to_address(_current));
        }
        rollback.release();
    }
}

template <typename Iter, typename Size, typename Alloc>
WJR_CONSTEXPR20 void uninitialized_value_construct_n_using_allocator(Iter first, Size n,
                                                                     Alloc &alloc) {
    auto _first = wjr::_iter_base(first);
    if constexpr (is_trivially_allocator_construct_v<Alloc, iterator_value_t<Iter>> &&
                  is_trivially_allocator_destroy_v<Alloc, iterator_value_t<Iter>>) {
        std::uninitialized_value_construct_n(_first, n);
    } else {
        _uninitialized_rollback<decltype(_first), Alloc> rollback(_first, &alloc);
        auto &_current = rollback.current();
        for (; n > 0; --n, (void)++_current) {
            std::allocator_traits<Alloc>::construct(alloc, wjr::to_address(_current));
        }
        rollback.release();
    }
}

template <typename IterInit, typename InitSe, typename T>
WJR_CONSTEXPR20 void uninitialized_fill(IterInit first, InitSe last, const T &value) {
    auto _first = _uninitialized_iter_base<InitSe>(std::move(first));
    auto _last = _uninitialized_iter_base<IterInit>(std::move(last));
    if constexpr (std::is_same_v<IterInit, InitSe>) {
        std::uninitialized_fill(_first, _last, value);
    } else {
        _uninitialized_rollback<decltype(_first)> rollback(_first);
        auto &_current = rollback.current();
        for (; _current != _last; ++_current) {
            wjr::construct_at(wjr::to_address(_current), value);
        }
        rollback.release();
    }
}

/**
 * @brief Fill the range [first, last) with value using allocator.
 *
 * @tparam T The value type. Use `default_construct_t` to default construct the
 * elements. Use `value_construct_t` to value construct the elements.
 */
template <typename IterInit, typename InitSe, typename Alloc, typename T>
WJR_CONSTEXPR20 void uninitialized_fill_using_allocator(IterInit first, InitSe last, Alloc &alloc,
                                                        const T &value) {
    if constexpr (std::is_same_v<T, default_construct_t>) {
        uninitialized_default_construct_using_allocator(first, last, alloc);
    } else if constexpr (std::is_same_v<T, value_construct_t>) {
        uninitialized_value_construct_using_allocator(first, last, alloc);
    } else {
        auto _first = _uninitialized_iter_base<InitSe>(std::move(first));
        auto _last = _uninitialized_iter_base<IterInit>(std::move(last));
        if constexpr (is_trivially_allocator_construct_v<Alloc, iterator_value_t<IterInit>,
                                                         const T &> &&
                      is_trivially_allocator_destroy_v<Alloc, iterator_value_t<IterInit>>) {
            wjr::uninitialized_fill(_first, _last, value);
        } else {
            _uninitialized_rollback<decltype(_first), Alloc> rollback(_first, &alloc);
            auto &_current = rollback.current();
            for (; _current != _last; ++_current) {
                std::allocator_traits<Alloc>::construct(alloc, wjr::to_address(_current), value);
            }
            rollback.release();
        }
    }
}

/**
 * @brief Fill the range [first, first + n) with value using allocator.
 *
 * @tparam T The value type. Use `default_construct_t` to default construct the
 * elements. Use `value_construct_t` to value construct the elements.
 */
template <typename Iter, typename Size, typename Alloc, typename T>
WJR_CONSTEXPR20 void uninitialized_fill_n_using_allocator(Iter first, Size n, Alloc &alloc,
                                                          const T &value) {
    if constexpr (std::is_same_v<T, default_construct_t>) {
        uninitialized_default_construct_n_using_allocator(first, n, alloc);
    } else if constexpr (std::is_same_v<T, value_construct_t>) {
        uninitialized_value_construct_n_using_allocator(first, n, alloc);
    } else {
        auto _first = wjr::_iter_base(first);
        if constexpr (is_trivially_allocator_construct_v<Alloc, iterator_value_t<Iter>,
                                                         const T &> &&
                      is_trivially_allocator_destroy_v<Alloc, iterator_value_t<Iter>>) {
            std::uninitialized_fill_n(_first, n, value);
        } else {
            _uninitialized_rollback<decltype(_first), Alloc> rollback(_first, &alloc);
            auto &_current = rollback.current();
            for (; n > 0; --n, (void)++_current) {
                std::allocator_traits<Alloc>::construct(alloc, wjr::to_address(_current), value);
            }
            rollback.release();
        }
    }
}

template <typename Iter, typename Alloc>
WJR_CONSTEXPR20 void destroy_at_using_allocator(Iter iter, Alloc &alloc) noexcept([] {
    using pointer = decltype(wjr::to_address(std::declval<Iter &>()));
    if constexpr (is_trivially_allocator_destroy_v<Alloc, iterator_value_t<Iter>>) {
        return std::is_nothrow_destructible_v<std::remove_pointer_t<pointer>>;
    } else {
        return noexcept(std::allocator_traits<Alloc>::destroy(std::declval<Alloc &>(),
                                                              std::declval<pointer>()));
    }
}()) {
    if constexpr (is_trivially_allocator_destroy_v<Alloc, iterator_value_t<Iter>>) {
        std::destroy_at(wjr::to_address(iter));
    } else {
        std::allocator_traits<Alloc>::destroy(alloc, wjr::to_address(iter));
    }
}

template <typename IterInit, typename InitSe>
WJR_CONSTEXPR20 void destroy(IterInit first, InitSe last) {
    auto _first = _uninitialized_iter_base<InitSe>(std::move(first));
    auto _last = _uninitialized_iter_base<IterInit>(std::move(last));
    if constexpr (std::is_same_v<IterInit, InitSe>) {
        std::destroy(_first, _last);
    } else {
        for (; _first != _last; ++_first) {
            std::destroy_at(wjr::to_address(_first));
        }
    }
}

template <typename IterInit, typename InitSe, typename Alloc>
WJR_CONSTEXPR20 void destroy_using_allocator(IterInit first, InitSe last, Alloc &alloc) {
    auto _first = _uninitialized_iter_base<InitSe>(std::move(first));
    auto _last = _uninitialized_iter_base<IterInit>(std::move(last));
    if constexpr (is_trivially_allocator_destroy_v<Alloc, iterator_value_t<IterInit>>) {
        wjr::destroy(_first, _last);
    } else {
        for (; _first != _last; ++_first) {
            std::allocator_traits<Alloc>::destroy(alloc, wjr::to_address(_first));
        }
    }
}

template <typename Iter, typename Size, typename Alloc>
WJR_CONSTEXPR20 void destroy_n_using_allocator(Iter first, Size n, Alloc &alloc) {
    auto _first = wjr::_iter_base(first);
    if constexpr (is_trivially_allocator_destroy_v<Alloc, iterator_value_t<Iter>>) {
        std::destroy_n(_first, n);
    } else {
        for (; n > 0; --n, (void)++_first) {
            std::allocator_traits<Alloc>::destroy(alloc, wjr::to_address(_first));
        }
    }
}

template <typename T>
T *relocate_at(T *src, T *dst) noexcept(get_relocate_mode_v<T> == relocate_t::trivial ||
                                        (std::is_nothrow_move_constructible_v<T> &&
                                         std::is_nothrow_destructible_v<T>)) {
    if constexpr (get_relocate_mode_v<T> == relocate_t::trivial) {
        builtin_memcpy(dst, src, sizeof(T));
    } else {
        wjr::construct_at(dst, std::move(*src));
        std::destroy_at(src);
    }

    return dst;
}

/// @note Once constructed, the destination stays live if destroying the source throws.
template <typename T, typename Alloc>
T *uninitialized_relocate_at_using_allocator(T *src, T *dst, Alloc &alloc) noexcept([] {
    if constexpr (is_trivially_allocator_v<Alloc>) {
        return noexcept(relocate_at(std::declval<T *>(), std::declval<T *>()));
    } else {
        return noexcept(wjr::uninitialized_construct_using_allocator(
                   std::declval<T *>(), std::declval<Alloc &>(), std::declval<T &&>())) &&
               noexcept(destroy_at_using_allocator(std::declval<T *>(), std::declval<Alloc &>()));
    }
}()) {
    if constexpr (is_trivially_allocator_v<Alloc>) {
        return relocate_at(src, dst);
    } else {
        wjr::uninitialized_construct_using_allocator(dst, alloc, std::move(*src));
        destroy_at_using_allocator(src, alloc);
    }

    return dst;
}

template <typename InputItInit, typename InputItSe, typename OutputIt>
OutputIt uninitialized_relocate(InputItInit first, InputItSe last, OutputIt dest) {
    if (first == last) {
        return dest;
    }
    using InputValue = iterator_value_t<InputItInit>;
    using OutputValue = iterator_value_t<OutputIt>;

    auto _first = _uninitialized_iter_base<InputItSe>(std::move(first));
    auto _last = _uninitialized_iter_base<InputItInit>(std::move(last));
    auto _dest = wjr::_iter_base(dest);

    if constexpr (std::is_same_v<InputItInit, InputItSe> &&
                  std::is_same_v<InputValue, OutputValue> &&
                  is_contiguous_iterator_v<InputItInit> && is_contiguous_iterator_v<OutputIt> &&
                  get_relocate_mode_v<InputValue> == relocate_t::trivial) {
        const auto n = _last - _first;
        maybe_null_memcpy(wjr::to_address(_dest), wjr::to_address(_first), n * sizeof(InputValue));
        return wjr::_iter_wrap(dest, _dest + n);
    } else if constexpr (std::is_same_v<InputValue, OutputValue> &&
                         get_relocate_mode_v<InputValue> == relocate_t::maybe_trivial) {
        for (; _first != _last; ++_dest, (void)++_first) {
            wjr::construct_at(wjr::to_address(_dest), std::move(*_first));
            std::destroy_at(wjr::to_address(_first));
        }

        return wjr::_iter_wrap(dest, _dest);
    } else {
        _dest = wjr::uninitialized_move(_first, _last, _dest);
        wjr::destroy(std::move(_first), std::move(_last));
        return wjr::_iter_wrap(dest, _dest);
    }
}

template <typename InputIt, typename OutputIt>
OutputIt uninitialized_relocate_restrict(InputIt first, InputIt last, OutputIt dest) {
    return wjr::_iter_wrap(dest, uninitialized_relocate(_add_restrict(wjr::_iter_base(first)),
                                                        _add_restrict(wjr::_iter_base(last)),
                                                        _add_restrict(wjr::_iter_base(dest))));
}

template <typename InputItInit, typename InputItSe, typename OutputIt, typename Alloc>
OutputIt uninitialized_relocate_using_allocator(InputItInit first, InputItSe last, OutputIt dest,
                                                Alloc &alloc) {
    using InputValue = iterator_value_t<InputItInit>;
    using OutputValue = iterator_value_t<OutputIt>;

    auto _first = _uninitialized_iter_base<InputItSe>(std::move(first));
    auto _last = _uninitialized_iter_base<InputItInit>(std::move(last));
    auto _dest = wjr::_iter_base(dest);

    if constexpr (is_trivially_allocator_construct_v<
                      Alloc, OutputValue,
                      std::remove_reference_t<iterator_reference_t<InputItInit>> &&> &&
                  is_trivially_allocator_destroy_v<Alloc, InputValue>) {
        return wjr::_iter_wrap(dest, uninitialized_relocate(_first, _last, _dest));
    } else if constexpr (std::is_same_v<InputValue, OutputValue> &&
                         get_relocate_mode_v<InputValue> == relocate_t::maybe_trivial) {
        for (; _first != _last; ++_dest, (void)++_first) {
            uninitialized_construct_using_allocator(_dest, alloc, std::move(*_first));
            destroy_at_using_allocator(_first, alloc);
        }

        return wjr::_iter_wrap(dest, _dest);
    } else {
        _dest = uninitialized_move_using_allocator(_first, _last, _dest, alloc);
        destroy_using_allocator(_first, _last, alloc);
        return wjr::_iter_wrap(dest, _dest);
    }
}

template <typename InputIt, typename OutputIt, typename Alloc>
OutputIt uninitialized_relocate_restrict_using_allocator(InputIt first, InputIt last, OutputIt dest,
                                                         Alloc &alloc) {
    return wjr::_iter_wrap(
        dest, uninitialized_relocate_using_allocator(_add_restrict(wjr::_iter_base(first)),
                                                     _add_restrict(wjr::_iter_base(last)),
                                                     _add_restrict(wjr::_iter_base(dest)), alloc));
}

template <typename InputIt, typename Size, typename OutputIt>
OutputIt uninitialized_relocate_n(InputIt first, Size n, OutputIt dest) {
    if (n == 0) {
        return dest;
    }
    using InputValue = iterator_value_t<InputIt>;
    using OutputValue = iterator_value_t<OutputIt>;

    auto _first = wjr::_iter_base(first);
    auto _dest = wjr::_iter_base(dest);

    if constexpr (std::is_same_v<InputValue, OutputValue> && is_contiguous_iterator_v<InputIt> &&
                  is_contiguous_iterator_v<OutputIt> &&
                  get_relocate_mode_v<InputValue> == relocate_t::trivial) {
        builtin_memcpy(wjr::to_address(_dest), wjr::to_address(_first), n * sizeof(InputValue));
        return wjr::_iter_wrap(dest, _dest + n);
    } else if constexpr (std::is_same_v<InputValue, OutputValue> &&
                         get_relocate_mode_v<InputValue> == relocate_t::maybe_trivial) {
        for (; n > 0; --n, (void)++_dest, (void)++_first) {
            wjr::construct_at(wjr::to_address(_dest), std::move(*_first));
            std::destroy_at(wjr::to_address(_first));
        }

        return wjr::_iter_wrap(dest, _dest);
    } else {
        _dest = wjr::uninitialized_move_n(_first, n, _dest);
        std::destroy_n(_first, n);
        return wjr::_iter_wrap(dest, _dest);
    }
}

template <typename InputIt, typename Size, typename OutputIt>
OutputIt uninitialized_relocate_n_restrict(InputIt first, Size n, OutputIt dest) {
    return wjr::_iter_wrap(dest, uninitialized_relocate_n(_add_restrict(wjr::_iter_base(first)), n,
                                                          _add_restrict(wjr::_iter_base(dest))));
}

template <typename InputIt, typename Size, typename OutputIt, typename Alloc>
OutputIt uninitialized_relocate_n_using_allocator(InputIt first, Size n, OutputIt dest,
                                                  Alloc &alloc) {
    using InputValue = iterator_value_t<InputIt>;
    using OutputValue = iterator_value_t<OutputIt>;

    auto _first = wjr::_iter_base(first);
    auto _dest = wjr::_iter_base(dest);

    if constexpr (is_trivially_allocator_construct_v<
                      Alloc, OutputValue,
                      std::remove_reference_t<iterator_reference_t<InputIt>> &&> &&
                  is_trivially_allocator_destroy_v<Alloc, InputValue>) {
        return wjr::_iter_wrap(dest, uninitialized_relocate_n(_first, n, _dest));
    } else if constexpr (std::is_same_v<InputValue, OutputValue> &&
                         get_relocate_mode_v<InputValue> == relocate_t::maybe_trivial) {
        for (; n > 0; --n, (void)++_first, (void)++_dest) {
            uninitialized_construct_using_allocator(_dest, alloc, std::move(*_first));
            destroy_at_using_allocator(_first, alloc);
        }

        return wjr::_iter_wrap(dest, _dest);
    } else {
        _dest = uninitialized_move_n_using_allocator(_first, n, _dest, alloc);
        destroy_n_using_allocator(_first, n, alloc);
        return wjr::_iter_wrap(dest, _dest);
    }
}

template <typename InputIt, typename Size, typename OutputIt, typename Alloc>
OutputIt uninitialized_relocate_n_restrict_using_allocator(InputIt first, Size n, OutputIt dest,
                                                           Alloc &alloc) {
    return wjr::_iter_wrap(dest, uninitialized_relocate_n_using_allocator(
                                     _add_restrict(wjr::_iter_base(first)), n,
                                     _add_restrict(wjr::_iter_base(dest)), alloc));
}

template <typename T>
struct _aligned_storage_t {
    T *operator&() noexcept { return static_cast<T *>(static_cast<void *>(this)); }
    const T *operator&() const noexcept { return static_cast<T *>(static_cast<void *>(this)); }

    alignas(T) std::byte buf[sizeof(T)];
};

template <typename T, bool Constructor, bool Destructor>
struct _uninitialized_base;

/**
 * @brief Keep separate default constructors to preserve inherited storage triviality.
 * @note GCC 12 loses trivial default construction in uninitialized<int> when these
 * constructors are replaced by constrained prospective constructors in one template.
 */
#define WJR_REGISTER_UNION_BASE(CON, DES)                                                          \
    template <typename T>                                                                          \
    struct _uninitialized_base<T, CON, DES> {                                                      \
        _uninitialized_base(const _uninitialized_base &) = default;                                \
        _uninitialized_base(_uninitialized_base &&) = default;                                     \
        _uninitialized_base &operator=(const _uninitialized_base &) = default;                     \
        _uninitialized_base &operator=(_uninitialized_base &&) = default;                          \
                                                                                                   \
        constexpr _uninitialized_base() WJR_PP_BOOL_IF(CON, = default, noexcept {});               \
                                                                                                   \
        template <typename... Args>                                                                \
        constexpr _uninitialized_base(Args &&...args) noexcept(                                    \
            std::is_nothrow_constructible_v<T, Args...>)                                           \
            : m_value(std::forward<Args>(args)...) {}                                              \
                                                                                                   \
        constexpr _uninitialized_base(enable_default_constructor_t) noexcept {}                    \
                                                                                                   \
        ~_uninitialized_base() WJR_PP_BOOL_IF(DES, = default, noexcept {});                        \
                                                                                                   \
        union {                                                                                    \
            T m_value;                                                                             \
            _aligned_storage_t<T> m_storage;                                                       \
        };                                                                                         \
    }

WJR_REGISTER_UNION_BASE(0, 0);
WJR_REGISTER_UNION_BASE(0, 1);
WJR_REGISTER_UNION_BASE(1, 0);
WJR_REGISTER_UNION_BASE(1, 1);

#undef WJR_REGISTER_UNION_BASE

template <typename T>
using _uninitialized_base_selector =
    _uninitialized_base<T, std::is_trivially_default_constructible_v<T>,
                        std::is_trivially_destructible_v<T>>;

template <typename T>
struct _uninitialized_control_base : _uninitialized_base_selector<T> {
private:
    using Mybase = _uninitialized_base_selector<T>;

public:
    using Mybase::Mybase;

    template <typename U = T>
    requires(std::is_copy_constructible_v<U>)
    WJR_CONSTEXPR20 void _copy_construct(const _uninitialized_control_base &other) noexcept(
        std::is_nothrow_copy_constructible_v<T>) {
        wjr::construct_at(std::addressof(this->m_value), other.m_value);
    }

    template <typename U = T>
    requires(std::is_move_constructible_v<U>)
    WJR_CONSTEXPR20 void _move_construct(_uninitialized_control_base &&other) noexcept(
        std::is_nothrow_move_constructible_v<T>) {
        wjr::construct_at(std::addressof(this->m_value), std::move(other.m_value));
    }

    template <typename U = T>
    requires(std::is_copy_assignable_v<U>)
    WJR_CONSTEXPR20 void _copy_assign(const _uninitialized_control_base &other) noexcept(
        std::is_nothrow_copy_assignable_v<T>) {
        this->m_value = other.m_value;
    }

    template <typename U = T>
    requires(std::is_move_assignable_v<U>)
    WJR_CONSTEXPR20 void _move_assign(_uninitialized_control_base &&other) noexcept(
        std::is_nothrow_move_assignable_v<T>) {
        this->m_value = std::move(other.m_value);
    }
};

template <typename T>
using _uninitialized_control_selector = control_special_members_base<
    _uninitialized_control_base<T>,
    std::is_trivially_copy_constructible_v<T> || !std::is_copy_constructible_v<T>,
    std::is_trivially_move_constructible_v<T> || !std::is_move_constructible_v<T>,
    std::is_trivially_copy_assignable_v<T> || !std::is_copy_assignable_v<T>,
    std::is_trivially_move_assignable_v<T> || !std::is_move_assignable_v<T>>;

template <typename T, bool Enable>
struct _uninitialized_enabler {
    using type = enable_special_members_base<true, true, false, false, false, false>;
};

template <typename T>
struct _uninitialized_enabler<T, true> {
    using type =
        enable_special_members_base<true, true, std::is_copy_constructible_v<T>,
                                    std::is_move_constructible_v<T>, std::is_copy_assignable_v<T>,
                                    std::is_move_assignable_v<T>>;
};

template <typename T, bool Enable>
using _uninitialized_enabler_t = typename _uninitialized_enabler<T, Enable>::type;

template <typename T, bool Enable>
class WJR_EMPTY_BASES _uninitialized : _uninitialized_control_selector<T>,
                                       _uninitialized_enabler_t<T, Enable> {
    using Mybase = _uninitialized_control_selector<T>;

public:
    using value_type = T;

    WJR_ENABLE_DEFAULT_SPECIAL_MEMBERS(_uninitialized);

    template <typename U>
    requires(!std::same_as<remove_cvref_t<U>, _uninitialized> &&
             lifetime_detail::constructible_from<T, U>)
    constexpr _uninitialized(U &&u) noexcept(std::is_nothrow_constructible_v<T, U>)
        : Mybase(std::forward<U>(u)) {}

    template <typename... Args>
    requires(sizeof...(Args) > 1 && lifetime_detail::constructible_from<Mybase, Args...>)
    constexpr _uninitialized(Args &&...args) noexcept(
        std::is_nothrow_constructible_v<Mybase, Args...>)
        : Mybase(std::forward<Args>(args)...) {}

    constexpr _uninitialized(default_construct_t) noexcept : Mybase() {}

    template <typename... Args>
    requires lifetime_detail::constructible_from<T, Args...>
    constexpr T &
    emplace(Args &&...args) noexcept(std::is_nothrow_constructible_v<Mybase, Args...>) {
        wjr::construct_at(get(), std::forward<Args>(args)...);
        return this->m_value;
    }

    constexpr void reset() noexcept(std::is_nothrow_destructible_v<T>) { std::destroy_at(get()); }

    constexpr T &operator*() & noexcept { return this->m_value; }
    constexpr const T &operator*() const & noexcept { return this->m_value; }
    constexpr T &&operator*() && noexcept { return static_cast<T &&>(this->operator*()); }
    constexpr const T &&operator*() const && noexcept {
        return static_cast<const T &&>(this->operator*());
    }

    constexpr T *get() noexcept { return std::addressof(this->m_value); }
    constexpr const T *get() const noexcept { return std::addressof(this->m_value); }

    constexpr T *operator->() noexcept { return get(); }
    constexpr const T *operator->() const noexcept { return get(); }
};

/**
 * @class uninitialized
 *
 * @details Uninitialized object. Make trivially constructible and destructible
 * of any type. At present, the detector for detecting the legality of states
 * under DEBUG has been removed.
 *
 */
template <typename T>
class uninitialized : public _uninitialized<T, false> {
    using Mybase = _uninitialized<T, false>;

public:
    using Mybase::Mybase;
};

/// @private
template <typename T, bool = true>
class _lazy_initialized_base : public _uninitialized<T, true> {
    using Mybase = _uninitialized<T, true>;

public:
    using Mybase::Mybase;
};

/// @private
template <typename T>
class _lazy_initialized_base<T, false> : public _uninitialized<T, true> {
    using Mybase = _uninitialized<T, true>;

public:
    using Mybase::Mybase;

    ~_lazy_initialized_base() noexcept(noexcept(this->reset())) { this->reset(); }
};

/// @private
template <typename T>
using lazy_initialized_base = _lazy_initialized_base<T, std::is_trivially_destructible_v<T>>;

template <typename T>
class lazy_initialized : public lazy_initialized_base<T> {
    using Mybase = lazy_initialized_base<T>;

public:
    using Mybase::Mybase;
};

} // namespace wjr

#endif // WJR_MEMORY_UNINITIALIZED_HPP__