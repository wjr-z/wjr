/**
 * @file container/detail.hpp
 * @brief Container operation function objects
 * @author wjr
 *
 * Provides generic function objects for container operations like
 * resize, append, reserve, and insert with customization point support.
 */

#ifndef WJR_CONTAINER_DETAIL_HPP__
#define WJR_CONTAINER_DETAIL_HPP__

#include <type_traits>
#include <utility>

#include <wjr/iterator/detail.hpp>

namespace wjr {

namespace container_detail {

template <typename Container, typename... Args>
concept member_resizable =
    requires(Container &cont, Args &&...args) { cont.resize(std::forward<Args>(args)...); };

template <typename Container, typename... Args>
concept member_appendable =
    requires(Container &cont, Args &&...args) { cont.append(std::forward<Args>(args)...); };

template <typename Container, typename Size>
concept member_reservable =
    requires(Container &cont, Size &&n) { cont.reserve(std::forward<Size>(n)); };

template <typename Container, typename... Args>
concept member_insertable = requires(Container &cont, Args &&...args) {
    cont.insert(cont.cbegin(), std::forward<Args>(args)...);
    cont.insert(cont.cend(), std::forward<Args>(args)...);
};

} // namespace container_detail

template <typename Container>
struct resize_fn_impl_base {
    template <typename... Args>
    requires container_detail::member_resizable<Container, Args...>
    WJR_INTRINSIC_INLINE static constexpr void
    resize(Container &cont,
           Args &&...args) noexcept(noexcept(cont.resize(std::forward<Args>(args)...))) {
        cont.resize(std::forward<Args>(args)...);
    }
};

template <typename Container>
struct resize_fn_impl : resize_fn_impl_base<Container> {};

/// @brief Whether resize customization accepts the forwarded arguments on a container lvalue.
template <typename Container, typename... Args>
concept resizable_container = requires(Container &cont, Args &&...args) {
    resize_fn_impl<Container>::resize(cont, std::forward<Args>(args)...);
};

struct resize_fn {
    template <typename Container, typename... Args>
    requires resizable_container<Container, Args...>
    constexpr void operator()(Container &cont, Args &&...args) const
        noexcept(noexcept(resize_fn_impl<Container>::resize(cont, std::forward<Args>(args)...))) {
        resize_fn_impl<Container>::resize(cont, std::forward<Args>(args)...);
    }
};

inline constexpr resize_fn resize{};

template <typename Container>
struct append_fn_impl_base {
    template <typename... Args>
    requires container_detail::member_appendable<Container, Args...>
    WJR_INTRINSIC_INLINE static constexpr void
    append(Container &cont,
           Args &&...args) noexcept(noexcept(cont.append(std::forward<Args>(args)...))) {
        cont.append(std::forward<Args>(args)...);
    }
};

template <typename Container>
struct append_fn_impl : append_fn_impl_base<Container> {};

/// @brief Whether append customization accepts the forwarded arguments on a container lvalue.
template <typename Container, typename... Args>
concept appendable_container = requires(Container &cont, Args &&...args) {
    append_fn_impl<Container>::append(cont, std::forward<Args>(args)...);
};

struct append_fn {
    template <typename Container, typename... Args>
    requires appendable_container<Container, Args...>
    constexpr void operator()(Container &cont, Args &&...args) const
        noexcept(noexcept(append_fn_impl<Container>::append(cont, std::forward<Args>(args)...))) {
        append_fn_impl<Container>::append(cont, std::forward<Args>(args)...);
    }
};

inline constexpr append_fn append{};

// Preserve the legacy traits while sharing the operation constraints above.
template <typename Container, typename Size, typename... Args>
struct has__container_resize
    : std::bool_constant<container_detail::member_resizable<Container, Size, Args...>> {};

template <typename Container, typename Size, typename... Args>
inline constexpr bool has__container_resize_v =
    has__container_resize<Container, Size, Args...>::value;

template <typename Container, typename... Args>
struct has__container_append
    : std::bool_constant<container_detail::member_appendable<Container, Args...>> {};

template <typename Container, typename... Args>
inline constexpr bool has__container_append_v = has__container_append<Container, Args...>::value;

template <typename Container, typename Size, typename... Args>
struct has_container_resize : std::bool_constant<resizable_container<Container, Size, Args...>> {};

template <typename Container, typename Size, typename... Args>
inline constexpr bool has_container_resize_v =
    has_container_resize<Container, Size, Args...>::value;

template <typename Container, typename... Args>
struct has_container_append : std::bool_constant<appendable_container<Container, Args...>> {};

template <typename Container, typename... Args>
inline constexpr bool has_container_append_v = has_container_append<Container, Args...>::value;

template <typename Container, typename Size, typename... Args>
struct has_container_reserve
    : std::bool_constant<container_detail::member_reservable<Container, Size>> {};

template <typename Container, typename Size, typename... Args>
inline constexpr bool has_container_reserve_v =
    has_container_reserve<Container, Size, Args...>::value;

template <typename Container, typename... Args>
struct has_container_insert
    : std::bool_constant<container_detail::member_insertable<Container, Args...>> {};

template <typename Container, typename... Args>
inline constexpr bool has_container_insert_v = has_container_insert<Container, Args...>::value;

template <typename Container, typename Size>
requires(resizable_container<Container, Size &> ||
         resizable_container<Container, Size &, decltype((default_construct))>)
WJR_INTRINSIC_INLINE constexpr void try_uninitialized_resize(Container &cont, Size sz) {
    if constexpr (resizable_container<Container, Size &, decltype((default_construct))>) {
        resize(cont, sz, default_construct);
    } else {
        resize(cont, sz);
    }
}

namespace container_detail {

template <typename Container, typename Size>
concept append_by_resize =
    requires(Container &cont, Size &sz) { wjr::try_uninitialized_resize(cont, cont.size() + sz); };

} // namespace container_detail

template <typename Container, typename Size>
requires(appendable_container<Container, Size &, decltype((default_construct))> ||
         container_detail::append_by_resize<Container, Size> ||
         appendable_container<Container, Size &>)
WJR_INTRINSIC_INLINE constexpr void try_uninitialized_append(Container &cont, Size sz) {
    if constexpr (appendable_container<Container, Size &, decltype((default_construct))>) {
        append(cont, sz, default_construct);
    } else if constexpr (container_detail::append_by_resize<Container, Size>) {
        try_uninitialized_resize(cont, cont.size() + sz);
    } else {
        append(cont, sz);
    }
}

/// @private
template <typename T, typename = void>
struct _container_traits_base_iterator_helper {
    using iterator = T;
};

/// @private
template <typename T>
struct _container_traits_base_iterator_helper<T, std::void_t<typename T::iterator>> {
    using iterator = typename T::iterator;
};

/// @private
template <typename Container>
struct _container_traits_base {
private:
    using iterator = typename _container_traits_base_iterator_helper<Container>::iterator;

public:
    /// @todo Use ranges::contiguous_range to check if the container is contiguous
    constexpr static bool is_contiguous_v = is_contiguous_iterator_v<iterator>;

    /**
     * @details Trivially contiguous means that the container can be resized and
     * then filled, and the result should be consistent with the element by
     * element push_back result. It does not verify whether the element is
     * trial. Because different containers may have different ways of
     * constructing elements. The main purpose is for types like
     * std::basic_string<CharT, Traits, Alloc>, and for unknown Traits, it
     * should not be assumed that filling after resizing yields the same result
     * as using Traits::copy.
     *
     */
    constexpr static bool is_trivially_contiguous_v = is_contiguous_v;
};

template <typename Container>
struct container_traits;

} // namespace wjr

#endif // WJR_CONTAINER_DETAIL_HPP__
