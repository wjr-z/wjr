/**
 * @file vector.hpp
 * @author wjr
 * @brief Contiguous vectors with a compile-time storage policy.
 * @details See vector_detail::storage for the common representation. Storage
 * defaults to an empty state without allocation. The vector manages element
 * lifetimes and calls deallocate or the optional destroy_and_deallocate hook.
 *
 * uninitialized_construct(other, size, capacity, allocator) publishes allocation
 * metadata only on success. take_storage(other, allocator) transfers ownership
 * and leaves the source safe for destruction. An optional grow_storage_type
 * may hold a temporary allocation without the owner's inline buffer.
 *
 * swap_storage(other, allocator) implements storage-specific swap. Optional
 * empty(), shrink_to_fit() and deallocate_nonnull(allocator) override the
 * corresponding generic paths. See vector_detail::storage_capabilities.
 *
 * @todo
 * 1. small vector. Not in accordance with standards.
 * 2. realloc. It is necessary for weak_stack_allcoator. Because this allocator can easily expand in
 * place and do not clear any data.
 * 3. take_storage from init state?
 *
 * @version 0.3
 * @date 2025-03-09
 *
 * @copyright Copyright (c) 2025
 *
 */

#ifndef WJR_CONTAINER_VECTOR_HPP__
#define WJR_CONTAINER_VECTOR_HPP__

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstring>
#include <functional>
#include <limits>
#include <memory>
#include <new>
#include <stdexcept>
#include <type_traits>

#include <wjr/compressed_pair.hpp>
#include <wjr/concept/ranges_base.hpp>
#include <wjr/container/container_fn.hpp>
#include <wjr/container/detail/range_size.hpp>
#include <wjr/container/detail/storage_traits.hpp>
#include <wjr/container/detail/vector_size_reference.hpp>
#include <wjr/iterator/contiguous_iterator_adapter.hpp>
#include <wjr/math/detail.hpp>
#include <wjr/memory/allocate_at_least.hpp>
#include <wjr/memory/copy.hpp>
#include <wjr/memory/temporary_value_allocator.hpp>

namespace wjr {

namespace vector_detail {
template <typename Alloc, typename T>
inline constexpr bool is_nothrow_relocation_v =
    is_trivially_allocator_construct_v<Alloc, T, T &&> &&
    is_trivially_allocator_destroy_v<Alloc, T> &&
    (get_relocate_mode_v<T> == relocate_t::trivial ||
     (std::is_nothrow_destructible_v<T> && std::is_nothrow_move_constructible_v<T>));

template <typename Range, typename T>
concept insertable_range = detail::_container_compatible_range<Range, T> &&
                           std::is_move_constructible_v<T> && std::is_move_assignable_v<T> &&
                           std::is_assignable_v<T &, std::ranges::range_reference_t<Range>>;
} // namespace vector_detail

template <typename T, typename Alloc>
class vector_storage_traits {
    using _Alty = typename std::allocator_traits<Alloc>::template rebind_alloc<T>;
    using _Alty_traits = std::allocator_traits<_Alty>;

public:
    /// @brief Supply the standard aliases when a storage policy inherits these traits.
    using storage_traits_type = vector_storage_traits;
    using value_type = T;
    using pointer = typename _Alty_traits::pointer;
    using const_pointer = typename _Alty_traits::const_pointer;
    using size_type = typename _Alty_traits::size_type;
    using difference_type = typename _Alty_traits::difference_type;
    using allocator_type = Alloc;
    using is_trivially_contiguous = std::true_type;
};

template <typename T, typename Alloc, typename Mybase, typename IsReallocatable>
class _default_vector_storage {
    using _Alty = typename std::allocator_traits<Alloc>::template rebind_alloc<T>;
    using _Alty_traits = std::allocator_traits<_Alty>;

public:
    using storage_traits_type = vector_storage_traits<T, Alloc>;
    using value_type = typename storage_traits_type::value_type;
    using pointer = typename storage_traits_type::pointer;
    using const_pointer = typename storage_traits_type::const_pointer;
    using size_type = typename storage_traits_type::size_type;
    using difference_type = typename storage_traits_type::difference_type;
    using allocator_type = typename storage_traits_type::allocator_type;
    using is_reallocatable = IsReallocatable;

protected:
    struct Data {
        pointer m_data = nullptr;
        pointer m_end = nullptr;
        pointer m_buffer = nullptr;
    };

    using size_ref = default_vector_size_reference<pointer, size_type>;

public:
    _default_vector_storage() = default;

    _default_vector_storage(_default_vector_storage &&) = delete;
    _default_vector_storage(const _default_vector_storage &) = delete;
    _default_vector_storage &operator=(const _default_vector_storage &) = delete;
    _default_vector_storage &operator=(_default_vector_storage &&) = delete;

    ~_default_vector_storage() = default;

    WJR_CONSTEXPR20 void deallocate_nonnull(_Alty &al) noexcept(
        noexcept(_Alty_traits::deallocate(al, this->data(), this->capacity()))) {
        WJR_ASSERT_ASSUME_L2(data() != nullptr);
        WJR_ASSERT_ASSUME_L2(capacity() != 0);
        _Alty_traits::deallocate(al, data(), capacity());
    }

    WJR_CONSTEXPR20 void deallocate(_Alty &al) noexcept(noexcept(deallocate_nonnull(al))) {
        if WJR_BUILTIN_CONSTANT_CONSTEXPR (WJR_BUILTIN_CONSTANT_P_TRUE(data() == nullptr)) {
            return;
        }

        if (data() != nullptr) {
            deallocate_nonnull(al);
        }
    }

    WJR_CONSTEXPR20 void
    destroy_and_deallocate(_Alty &al) noexcept(std::is_nothrow_destructible_v<value_type> &&
                                               noexcept(deallocate_nonnull(al))) {
        if WJR_BUILTIN_CONSTANT_CONSTEXPR (WJR_BUILTIN_CONSTANT_P_TRUE(data() == nullptr)) {
            return;
        }

        if (data() != nullptr) {
            destroy_using_allocator(m_storage.m_data, m_storage.m_end, al);
            deallocate_nonnull(al);
        }
    }

    WJR_CONSTEXPR20 static void
    uninitialized_construct(Mybase &other, size_type size, size_type capacity,
                            _Alty &al) noexcept(noexcept(allocate_at_least(al, capacity))) {
        const auto result = allocate_at_least(al, capacity);

        other.m_storage = {
            result.ptr,
            result.ptr + size,
            result.ptr + result.count,
        };
    }

    constexpr void take_storage(Mybase &other, _Alty &) noexcept {
        auto &other_storage = other.m_storage;
        m_storage = std::move(other_storage);
        other_storage.m_data = nullptr;
    }

    constexpr void swap_storage(Mybase &other, _Alty &) noexcept {
        std::swap(m_storage, other.m_storage);
    }

    WJR_PURE constexpr size_ref size() noexcept {
        return size_ref(m_storage.m_data, m_storage.m_end);
    }

    WJR_PURE constexpr size_type size() const noexcept {
        return m_storage.m_end - m_storage.m_data;
    }

    WJR_PURE constexpr size_type capacity() const noexcept {
        return m_storage.m_buffer - m_storage.m_data;
    }

    WJR_PURE constexpr pointer data() noexcept { return m_storage.m_data; }
    WJR_PURE constexpr const_pointer data() const noexcept { return m_storage.m_data; }

private:
    template <typename>
    friend class basic_vector;

    // The append path can use these directly without rebuilding pointers from distances.
    constexpr pointer _append_end() noexcept { return m_storage.m_end; }
    constexpr pointer _append_limit() noexcept { return m_storage.m_buffer; }

protected:
    Data m_storage;
};

/**
 * @brief Default vector storage
 *
 * @details Use one pointer ans two size_type currently.
 *
 */
template <typename T, typename Alloc>
class default_vector_storage
    : public _default_vector_storage<T, Alloc, default_vector_storage<T, Alloc>, std::true_type> {};

template <typename T, typename Alloc>
struct get_relocate_mode<default_vector_storage<T, Alloc>> {
    static constexpr relocate_t value = relocate_t::trivial;
};

template <typename T, typename Alloc>
class fixed_vector_storage
    : public _default_vector_storage<T, Alloc, fixed_vector_storage<T, Alloc>, std::false_type> {};

template <typename T, typename Alloc>
struct get_relocate_mode<fixed_vector_storage<T, Alloc>> {
    static constexpr relocate_t value = relocate_t::trivial;
};

template <typename T, size_t Capacity>
class inplace_vector_storage {
    using Alloc = std::allocator<T>;
    using _Alty = typename std::allocator_traits<Alloc>::template rebind_alloc<T>;
    using _Alty_traits = std::allocator_traits<_Alty>;

public:
    using storage_traits_type = vector_storage_traits<T, Alloc>;
    using value_type = typename storage_traits_type::value_type;
    using pointer = typename storage_traits_type::pointer;
    using const_pointer = typename storage_traits_type::const_pointer;
    using size_type = typename storage_traits_type::size_type;
    using difference_type = typename storage_traits_type::difference_type;
    using allocator_type = typename storage_traits_type::allocator_type;
    using is_reallocatable = std::false_type;

private:
    static constexpr auto max_alignment = std::max<size_type>(alignof(T), alignof(size_type));

    struct Data {
        // Avoid zero-initialize m_data.
        Data() noexcept {}

        size_type m_size = 0;
        alignas(max_alignment) std::byte m_data[Capacity * sizeof(T)];
    };

    static constexpr bool _use_memcpy = is_trivially_allocator_construct_v<Alloc, T, T &&> &&
                                        is_trivially_allocator_destroy_v<Alloc, T> &&
                                        std::is_trivially_copyable_v<T> &&
                                        (Capacity * sizeof(T) <= 32);
    static constexpr size_t _memcpy_bytes = Capacity * sizeof(T);

public:
    static constexpr bool is_trivially_relocate_v = _use_memcpy;

    inplace_vector_storage() = default;

    inplace_vector_storage(const inplace_vector_storage &) = delete;
    inplace_vector_storage(inplace_vector_storage &&) = delete;
    inplace_vector_storage &operator=(const inplace_vector_storage &) = delete;
    inplace_vector_storage &operator=(inplace_vector_storage &&) = delete;

    ~inplace_vector_storage() = default;

    constexpr static void deallocate(_Alty &) noexcept { /* do nothing */ }

    constexpr static void uninitialized_construct(inplace_vector_storage &other, size_type size,
                                                  WJR_MAYBE_UNUSED size_type capacity,
                                                  _Alty &) noexcept {
        WJR_ASSERT_ASSUME(capacity <= Capacity, "capacity must be less than or equal to Capacity");
        other.m_storage.m_size = size;
    }

    WJR_CONSTEXPR20 void
    take_storage(inplace_vector_storage &other,
                 _Alty &al) noexcept(std::is_nothrow_move_constructible_v<value_type>) {
        auto &other_storage = other.m_storage;
        const auto lhs = _add_restrict(data());
        const auto rhs = _add_restrict(other.data());

        m_storage.m_size = other_storage.m_size;

        if constexpr (_use_memcpy) {
            if (other.size()) {
                builtin_memcpy(lhs, rhs, _memcpy_bytes);
            }
        } else {
            wjr::uninitialized_relocate_n_restrict_using_allocator(rhs, other_storage.m_size, lhs,
                                                                   al);
        }

        other_storage.m_size = 0;
    }

    WJR_CONSTEXPR20 void
    swap_storage(inplace_vector_storage &other,
                 _Alty &al) noexcept(std::is_nothrow_move_constructible_v<value_type>) {
        auto &other_storage = other.m_storage;
        auto *lhs = _add_restrict(data());
        auto lsize = size();
        auto *rhs = _add_restrict(other.data());
        auto rsize = other.size();

        if (lsize && rsize) {
            m_storage.m_size = rsize;
            other_storage.m_size = lsize;

            _simd_storage_t<T, Capacity> tmp;
            if constexpr (_use_memcpy) {
                builtin_memcpy(&tmp, lhs, _memcpy_bytes);
                builtin_memcpy(lhs, rhs, _memcpy_bytes);
                builtin_memcpy(rhs, &tmp, _memcpy_bytes);
            } else {
                if (lsize > rsize) {
                    std::swap(lhs, rhs);
                    std::swap(lsize, rsize);
                }

                wjr::uninitialized_relocate_n_restrict_using_allocator(lhs, lsize, &tmp, al);
                wjr::uninitialized_relocate_n_restrict_using_allocator(rhs, rsize, lhs, al);
                wjr::uninitialized_relocate_n_restrict_using_allocator(&tmp, lsize, rhs, al);
            }
        } else if (rsize) {
            if constexpr (_use_memcpy) {
                builtin_memcpy(lhs, rhs, _memcpy_bytes);
            } else {
                wjr::uninitialized_relocate_n_restrict_using_allocator(rhs, rsize, lhs, al);
            }
            m_storage.m_size = rsize;
            other_storage.m_size = 0;
        } else if (lsize) {
            if constexpr (_use_memcpy) {
                builtin_memcpy(rhs, lhs, _memcpy_bytes);
            } else {
                wjr::uninitialized_relocate_n_restrict_using_allocator(lhs, lsize, rhs, al);
            }

            other_storage.m_size = lsize;
            m_storage.m_size = 0;
        }
    }

    WJR_PURE constexpr size_type &size() noexcept { return m_storage.m_size; }
    WJR_PURE constexpr size_type size() const noexcept { return m_storage.m_size; }
    WJR_PURE static constexpr size_type capacity() noexcept { return Capacity; }

    constexpr pointer data() noexcept { return reinterpret_cast<pointer>(m_storage.m_data); }
    constexpr const_pointer data() const noexcept {
        return reinterpret_cast<const_pointer>(m_storage.m_data);
    }

private:
    Data m_storage;
};

template <typename T, size_t Capacity>
struct get_relocate_mode<inplace_vector_storage<T, Capacity>> {
    static constexpr relocate_t value = inplace_vector_storage<T, Capacity>::is_trivially_relocate_v
                                            ? relocate_t::trivial
                                            : relocate_t::maybe_trivial;
};

// Forward declaration for grow_storage
template <typename T, size_t Capacity, typename Alloc>
struct small_vector_grow_storage;

template <typename T, size_t Capacity, typename Alloc>
class small_vector_storage {
    using _Alty = typename std::allocator_traits<Alloc>::template rebind_alloc<T>;
    using _Alty_traits = std::allocator_traits<_Alty>;

    static constexpr bool _use_memcpy = is_trivially_allocator_construct_v<Alloc, T, T &&> &&
                                        is_trivially_allocator_destroy_v<Alloc, T> &&
                                        std::is_trivially_copyable_v<T> &&
                                        (Capacity * sizeof(T) <= 32);
    static constexpr size_t _memcpy_bytes = Capacity * sizeof(T);

public:
    using storage_traits_type = vector_storage_traits<T, Alloc>;
    using value_type = typename storage_traits_type::value_type;
    using pointer = typename storage_traits_type::pointer;
    using const_pointer = typename storage_traits_type::const_pointer;
    using size_type = typename storage_traits_type::size_type;
    using difference_type = typename storage_traits_type::difference_type;
    using allocator_type = typename storage_traits_type::allocator_type;
    using is_reallocatable = std::true_type;
    using grow_storage_type = small_vector_grow_storage<T, Capacity, Alloc>;

    // Avoid zero-initialize m_storage.
    small_vector_storage() noexcept {}

    small_vector_storage(const small_vector_storage &) = delete;
    small_vector_storage(small_vector_storage &&) = delete;
    small_vector_storage &operator=(const small_vector_storage &) = delete;
    small_vector_storage &operator=(small_vector_storage &&) = delete;

    ~small_vector_storage() = default;

    WJR_CONSTEXPR20 void deallocate(_Alty &al) noexcept(
        noexcept(_Alty_traits::deallocate(al, this->data(), this->capacity()))) {
        if WJR_BUILTIN_CONSTANT_CONSTEXPR (WJR_BUILTIN_CONSTANT_P_TRUE(_is_small())) {
            return;
        }

        if (_is_large()) {
            _Alty_traits::deallocate(al, data(), m_capacity);
        }
    }

    WJR_CONSTEXPR20 static void
    uninitialized_construct(small_vector_storage &other, size_type size, size_type capacity,
                            _Alty &al) noexcept(noexcept(allocate_at_least(al, capacity))) {
        if (_is_large_capacity(capacity)) {
            const auto result = allocate_at_least(al, capacity);
            other.m_data = result.ptr;
            other.m_capacity = result.count;
        }
        other.m_size = size;
    }

    // Construct grow_storage (always allocates, never uses small buffer)
    WJR_CONSTEXPR20 static void
    uninitialized_construct(grow_storage_type &other, size_type size, size_type capacity,
                            _Alty &al) noexcept(noexcept(allocate_at_least(al, capacity))) {
        const auto result = allocate_at_least(al, capacity);
        other.m_data = result.ptr;
        other.m_size = size;
        other.m_capacity = result.count;
    }

    WJR_CONSTEXPR20 void
    take_storage(small_vector_storage &WJR_RESTRICT other,
                 _Alty &al) noexcept(vector_detail::is_nothrow_relocation_v<_Alty, T>) {
        const auto rhs = _add_restrict(other.data());
        const auto count = other.size();
        if constexpr (vector_detail::is_nothrow_relocation_v<_Alty, T>) {
            m_size = count;
            other.m_size = 0;
        }

        if (other._is_small()) {
            _reset_small();
            if constexpr (!vector_detail::is_nothrow_relocation_v<_Alty, T>) {
                m_size = 0;
            }
            const auto lhs = _add_restrict(data());
            if constexpr (_use_memcpy) {
                if (count) {
                    builtin_memcpy(lhs, rhs, _memcpy_bytes);
                }
            } else if constexpr (vector_detail::is_nothrow_relocation_v<_Alty, T>) {
                wjr::uninitialized_relocate_n_restrict_using_allocator(rhs, count, lhs, al);
            } else {
                /// @note Keep all source lifetimes until construction succeeds, including hooks.
                wjr::uninitialized_move_n_restrict_using_allocator(rhs, count, lhs, al);
                wjr::destroy_n_using_allocator(rhs, count, al);
            }
        } else {
            m_data = other.m_data;
            m_capacity = other.m_capacity;
            other._reset_small();
        }
        if constexpr (!vector_detail::is_nothrow_relocation_v<_Alty, T>) {
            m_size = count;
            other.m_size = 0;
        }
    }

    // Take from grow_storage (grow_storage is always large, never small)
    WJR_CONSTEXPR20 void take_storage(grow_storage_type &WJR_RESTRICT other, _Alty &) noexcept {
        m_data = other.m_data;
        m_size = other.m_size;
        m_capacity = other.m_capacity;
        other.m_size = 0;
    }

    WJR_CONSTEXPR20 void
    swap_storage(small_vector_storage &other,
                 _Alty &al) noexcept(vector_detail::is_nothrow_relocation_v<_Alty, T>) {
        if constexpr (!vector_detail::is_nothrow_relocation_v<_Alty, T>) {
            small_vector_storage temporary;
            const auto cleanup = [&al](small_vector_storage *storage) {
                wjr::destroy_n_using_allocator(storage->data(), storage->size(), al);
                storage->deallocate(al);
            };
            std::unique_ptr<small_vector_storage, decltype(cleanup)> guard(&temporary, cleanup);
            temporary.take_storage(*this, al);
            take_storage(other, al);
            other.take_storage(temporary, al);
            return;
        }
        if (_is_small()) {
            if (other._is_small()) {
                _simd_storage_t<T, Capacity> tmp;

                auto *lhs = data();
                auto lsize = size();
                auto *rhs = other.data();
                auto rsize = other.size();

                if (lsize > rsize) {
                    std::swap(lhs, rhs);
                    std::swap(lsize, rsize);
                }

                wjr::uninitialized_relocate_n_restrict_using_allocator(lhs, lsize, &tmp, al);
                wjr::uninitialized_relocate_n_restrict_using_allocator(rhs, rsize, lhs, al);
                wjr::uninitialized_relocate_n_restrict_using_allocator(&tmp, lsize, rhs, al);
            } else {
                const size_type capacity = other.m_capacity;
                wjr::uninitialized_relocate_n_restrict_using_allocator(data(), size(),
                                                                       other._get_storage(), al);
                m_data = other.m_data;
                m_capacity = capacity;
                other._reset_small();
            }
        } else {
            if (other._is_small()) {
                const size_type capacity = m_capacity;
                wjr::uninitialized_relocate_n_restrict_using_allocator(other.data(), other.size(),
                                                                       _get_storage(), al);
                other.m_data = m_data;
                other.m_capacity = capacity;
                _reset_small();
            } else {
                std::swap(m_data, other.m_data);
                std::swap(m_capacity, other.m_capacity);
            }
        }

        std::swap(m_size, other.m_size);
    }

    WJR_PURE constexpr size_type &size() noexcept { return m_size; }
    WJR_PURE constexpr size_type size() const noexcept { return m_size; }
    size_type capacity() const noexcept { return _is_small() ? Capacity : m_capacity; }

    WJR_PURE constexpr pointer data() noexcept { return m_data; }
    WJR_PURE constexpr const_pointer data() const noexcept { return m_data; }

private:
    template <typename>
    friend class basic_vector;

    // Save the allocation before starting the inline array lifetime over m_capacity.
    grow_storage_type _release_to_inline() noexcept {
        grow_storage_type heap{m_data, m_size, m_capacity};
        ::new (static_cast<void *>(m_storage)) std::byte[sizeof(m_storage)];
        _reset_small();
        return heap;
    }

    bool _is_small() const noexcept { return m_data == _get_storage(); }
    bool _is_large() const noexcept { return !_is_small(); }
    void _reset_small() noexcept { m_data = _get_storage(); }

    static constexpr bool _is_small_capacity(size_type capacity) noexcept {
        return capacity <= Capacity;
    }

    static constexpr bool _is_large_capacity(size_type capacity) noexcept {
        return !_is_small_capacity(capacity);
    }

    pointer _get_storage() noexcept { return reinterpret_cast<pointer>(m_storage); }
    const_pointer _get_storage() const noexcept {
        return reinterpret_cast<const_pointer>(m_storage);
    }

    pointer m_data = reinterpret_cast<pointer>(m_storage);
    size_type m_size = 0;
    union {
        size_type m_capacity;
        alignas(alignof(T)) std::byte m_storage[Capacity * sizeof(T)];
    };
};

template <typename T, typename Alloc>
class small_vector_storage<T, 0, Alloc> : public default_vector_storage<T, Alloc> {};

template <typename T, size_t Capacity, typename Alloc>
struct get_relocate_mode<small_vector_storage<T, Capacity, Alloc>> {
    /// @note Inline storage contains a pointer to its own buffer.
    static constexpr relocate_t value =
        Capacity == 0 ? get_relocate_mode_v<default_vector_storage<T, Alloc>> : relocate_t::normal;
};

/**
 * @brief Grow storage for small_vector_storage
 *
 * @details Lightweight temporary storage used when small_vector grows beyond small capacity.
 * Owns only a heap allocation; it never uses the small buffer. Construction and
 * ownership transfer are delegated to small_vector_storage; deallocate releases
 * the allocation without destroying elements.
 */
template <typename T, size_t Capacity, typename Alloc>
struct small_vector_grow_storage {
    using allocator_type = typename std::allocator_traits<Alloc>::template rebind_alloc<T>;
    using allocator_traits = std::allocator_traits<allocator_type>;
    using pointer = typename allocator_traits::pointer;
    using size_type = typename allocator_traits::size_type;

    pointer m_data = nullptr;
    size_type m_size = 0;
    size_type m_capacity = 0;

    WJR_PURE constexpr pointer data() noexcept { return m_data; }
    WJR_PURE constexpr size_type &size() noexcept { return m_size; }
    WJR_CONSTEXPR20 void deallocate(allocator_type &allocator) noexcept(
        noexcept(allocator_traits::deallocate(allocator, m_data, m_capacity))) {
        allocator_traits::deallocate(allocator, m_data, m_capacity);
    }
};

namespace detail {
template <typename Storage>
struct get_grow_storage {
    using type = Storage;
};

template <typename Storage>
requires requires { typename Storage::grow_storage_type; }
struct get_grow_storage<Storage> {
    using type = typename Storage::grow_storage_type;
};

template <typename Storage>
using get_grow_storage_t = typename get_grow_storage<Storage>::type;
} // namespace detail

namespace vector_detail {
template <typename Storage>
inline constexpr bool supports_buffer_write = false;

template <typename T>
inline constexpr bool supports_buffer_write<default_vector_storage<T, std::allocator<T>>> = true;

template <typename T>
inline constexpr bool supports_buffer_write<fixed_vector_storage<T, std::allocator<T>>> = true;

template <typename T, size_t N>
inline constexpr bool supports_buffer_write<small_vector_storage<T, N, std::allocator<T>>> = true;

template <typename T, size_t N>
inline constexpr bool supports_buffer_write<inplace_vector_storage<T, N>> = true;

template <typename Op, typename T, typename Size, typename Storage>
concept buffer_writer =
    (std::integral<T> || std::same_as<T, std::byte>) && !std::same_as<T, bool> &&
    supports_buffer_write<Storage> && std::is_nothrow_invocable_v<Op, T *, Size> &&
    std::integral<std::invoke_result_t<Op, T *, Size>> &&
    !std::same_as<std::invoke_result_t<Op, T *, Size>, bool> &&
    (std::numeric_limits<std::invoke_result_t<Op, T *, Size>>::digits <=
     std::numeric_limits<Size>::digits);

} // namespace vector_detail

WJR_REGISTER_HAS_TYPE(vector_storage_deallocate_nonnull,
                      std::declval<Storage>().deallocate_nonnull(std::declval<Alty &>()), Storage,
                      Alty);
WJR_REGISTER_HAS_TYPE(vector_storage_destroy_and_deallocate,
                      std::declval<Storage>().destroy_and_deallocate(std::declval<Alty &>()),
                      Storage, Alty);
WJR_REGISTER_HAS_TYPE(vector_storage_shrink_to_fit, std::declval<Storage &>().shrink_to_fit(),
                      Storage);
WJR_REGISTER_HAS_TYPE(vector_storage_empty, std::declval<Storage>().empty(), Storage);

namespace vector_detail {

/**
 * @brief Common representation required by basic_vector.
 * @details A mutable length may be a proxy. The allocation and transfer operations
 * are checked separately so using an observer does not instantiate element moves.
 */
template <typename S>
concept storage = std::is_nothrow_default_constructible_v<S> &&
                  requires(S &s, const S &cs, typename S::size_type n) {
                      typename S::value_type;
                      typename S::allocator_type;
                      typename S::difference_type;
                      typename S::storage_traits_type::is_trivially_contiguous;
                      typename S::is_reallocatable;
                      { s.data() } -> std::convertible_to<typename S::pointer>;
                      { cs.data() } -> std::convertible_to<typename S::const_pointer>;
                      { cs.size() } -> std::convertible_to<typename S::size_type>;
                      { cs.capacity() } -> std::convertible_to<typename S::size_type>;
                      s.size() = n;
                  };

/**
 * @brief Static dispatch for a vector owner and its optional growth storage.
 * @details Probe the same receiver and rebound allocator used at the call site.
 * A temporary heap allocation can have a different transfer contract from its owner.
 */
template <typename S>
struct storage_capabilities {
    using allocator_type = typename std::allocator_traits<
        typename S::allocator_type>::template rebind_alloc<typename S::value_type>;
    using size_type = typename S::size_type;
    using size_reference = decltype(std::declval<S &>().size());
    using grow_storage_type = detail::get_grow_storage_t<S>;

    static constexpr bool has_empty = has_vector_storage_empty_v<const S &>;
    static constexpr bool has_shrink_to_fit = has_vector_storage_shrink_to_fit_v<S>;
    static constexpr bool has_deallocate_nonnull =
        has_vector_storage_deallocate_nonnull_v<S &, allocator_type>;
    static constexpr bool has_destroy_and_deallocate =
        has_vector_storage_destroy_and_deallocate_v<S &, allocator_type>;

    template <typename Other>
    static constexpr bool nothrow_construct =
        requires(S &s, Other &other, size_type size, size_type capacity, allocator_type &al) {
            { s.uninitialized_construct(other, size, capacity, al) } noexcept;
        };

    template <typename Other>
    static constexpr bool nothrow_take = requires(S &s, Other &other, allocator_type &al) {
        { s.take_storage(other, al) } noexcept;
    };

    static constexpr bool nothrow_swap = requires(S &s, S &other, allocator_type &al) {
        { s.swap_storage(other, al) } noexcept;
    };
};

} // namespace vector_detail
/**
 * @brief Customized vector by storage.
 *
 * @details Type of pointer is same as iterator.
 *
 */
template <typename Storage>
class basic_vector {
    static_assert(vector_detail::storage<Storage>, "basic_vector requires a vector storage policy");
    using _storage_traits = vector_detail::storage_capabilities<Storage>;

public:
    using value_type = typename Storage::value_type;
    using allocator_type = typename Storage::allocator_type;
    using storage_type = Storage;

private:
    using _Alty = typename _storage_traits::allocator_type;
    using _Alty_traits = std::allocator_traits<_Alty>;
    using _get_size_t = typename _storage_traits::size_reference;
    using IteratorTraits = storage_traits<storage_type>;

    using storage_fn_type = container_fn<_Alty>;
    friend class container_fn<_Alty>;

    template <typename T>
    friend struct get_relocate_mode;

    static constexpr relocate_t relocate_mode = get_common_relocate_mode_v<storage_type, _Alty>;

    template <typename _Mybase, typename _Tag, typename _Enable>
    friend struct container_of_fn;

    using _pair_type = cpair<_Alty, storage_type>;

public:
    static_assert(std::is_same_v<typename _Alty_traits::value_type, value_type>,
                  "allocator_type::value_type must be the same as value_type");

    using size_type = typename storage_type::size_type;
    using difference_type = typename storage_type::difference_type;
    using reference = value_type &;
    using const_reference = const value_type &;
    using pointer = typename Storage::pointer;
    using const_pointer = typename Storage::const_pointer;
    using iterator = contiguous_iterator_adapter<basic_vector, IteratorTraits>;
    using const_iterator = contiguous_const_iterator_adapter<basic_vector, IteratorTraits>;
    using reverse_iterator = std::reverse_iterator<iterator>;
    using const_reverse_iterator = std::reverse_iterator<const_iterator>;

    using storage_traits_type = typename storage_type::storage_traits_type;
    using is_trivially_contiguous = typename storage_traits_type::is_trivially_contiguous;
    using is_reallocatable = typename storage_type::is_reallocatable;

private:
    template <typename S>
    static constexpr bool _is_nothrow_take_storage_impl = _storage_traits::template nothrow_take<S>;

    static constexpr bool _is_nothrow_uninitialized_construct =
        _storage_traits::template nothrow_construct<storage_type>;
    static constexpr bool _is_nothrow_take_storage = _is_nothrow_take_storage_impl<storage_type>;
    static constexpr bool _can_move_elements =
        std::is_move_constructible_v<value_type> ||
        (get_relocate_mode_v<value_type> != relocate_t::trivial &&
         !is_trivially_allocator_construct_v<_Alty, value_type, value_type &&>);
    static constexpr bool _is_nothrow_swap_storage = _storage_traits::nothrow_swap;
    using _grow_storage_type = typename _storage_traits::grow_storage_type;

    static constexpr bool _is_nothrow_relocation =
        vector_detail::is_nothrow_relocation_v<_Alty, value_type>;

    static constexpr bool _can_shift_by_relocation = [] {
        if constexpr (requires { get_relocate_mode<value_type>::is_replaceable; }) {
            return get_relocate_mode<value_type>::is_replaceable &&
                   get_relocate_mode_v<value_type> == relocate_t::trivial &&
                   std::is_pointer_v<pointer> && std::is_nothrow_destructible_v<value_type> &&
                   is_trivially_allocator_construct_v<_Alty, value_type, value_type &&> &&
                   is_trivially_allocator_destroy_v<_Alty, value_type>;
        } else {
            return false;
        }
    }();

    class _construction_rollback {
    public:
        constexpr explicit _construction_rollback(basic_vector &owner) noexcept
            : m_owner(std::addressof(owner)) {}
        _construction_rollback(const _construction_rollback &) = delete;
        _construction_rollback &operator=(const _construction_rollback &) = delete;
        constexpr ~_construction_rollback() noexcept {
            if (m_owner != nullptr)
                m_owner->_get_size() = 0;
        }
        constexpr void release() noexcept { m_owner = nullptr; }

    private:
        basic_vector *m_owner;
    };

    struct _growth_deleter {
        _Alty *allocator;
        constexpr void operator()(_grow_storage_type *storage) const noexcept {
            storage->deallocate(*allocator);
        }
    };

    struct _no_storage_rollback {
        constexpr _no_storage_rollback(_grow_storage_type *, _growth_deleter) noexcept {}
        constexpr _no_storage_rollback(pointer, _Alty *) noexcept {}
        constexpr void release() noexcept {}
    };

    // Element guards own completed ranges. Only this guard owns the backing allocation.
    template <bool Needed>
    using _allocation_guard =
        std::conditional_t<Needed, std::unique_ptr<_grow_storage_type, _growth_deleter>,
                           _no_storage_rollback>;

    template <typename Ty>
    WJR_CONSTEXPR20 void _construct_n(const size_type n, Ty &&val) {
        if (WJR_LIKELY(n != 0)) {
            auto &al = _get_allocator();
            uninitialized_construct(n, n);
            _construction_rollback rollback(*this);
            wjr::uninitialized_fill_n_using_allocator(data(), n, al, std::forward<Ty>(val));
            rollback.release();
        }
    }

public:
    basic_vector() noexcept(std::is_nothrow_default_constructible_v<allocator_type>) = default;

    WJR_CONSTEXPR20 explicit basic_vector(const allocator_type &al) noexcept(
        std::is_nothrow_constructible_v<_Alty, const allocator_type &>)
        : m_pair(std::piecewise_construct, wjr::forward_as_tuple(al), wjr::forward_as_tuple()) {}

    WJR_CONSTEXPR20 explicit basic_vector(
        const size_type n,
        const allocator_type &al =
            allocator_type()) noexcept(std::is_nothrow_constructible_v<_Alty,
                                                                       const allocator_type &> &&
                                       noexcept(_construct_n(n, value_construct)))
        : basic_vector(al) {
        _construct_n(n, value_construct);
    }

    WJR_CONSTEXPR20
    basic_vector(
        size_type n, const value_type &val,
        const allocator_type &al =
            allocator_type()) noexcept(std::is_nothrow_constructible_v<_Alty,
                                                                       const allocator_type &> &&
                                       noexcept(_construct_n(n, val)))
        : basic_vector(al) {
        _construct_n(n, val);
    }

private:
    template <typename _Alloc>
    WJR_CONSTEXPR20 basic_vector(const basic_vector &other, _Alloc &&al, in_place_empty_t) noexcept(
        std::is_nothrow_constructible_v<_Alty, _Alloc &&> && _is_nothrow_uninitialized_construct &&
        std::is_nothrow_copy_constructible_v<value_type>)
        : basic_vector(al) {
        const auto size = other.size();
        if (WJR_LIKELY(size != 0)) {
            uninitialized_construct(size, size);
            _construction_rollback rollback(*this);
            wjr::uninitialized_copy_n_restrict_using_allocator(other.data(), size, data(),
                                                               _get_allocator());
            rollback.release();
        }
    }

    template <typename _Alloc>
    WJR_CONSTEXPR20 basic_vector(basic_vector &&other, _Alloc &&al, in_place_empty_t) noexcept(
        std::is_nothrow_constructible_v<_Alty, _Alloc &&> && _is_nothrow_take_storage)
        : basic_vector(al) {
        _take_storage(std::move(other));
    }

public:
    WJR_CONSTEXPR20
    basic_vector(const basic_vector &other) noexcept(noexcept(basic_vector(
        other, _Alty_traits::select_on_container_copy_construction(other._get_allocator()),
        in_place_empty)))
        : basic_vector(other,
                       _Alty_traits::select_on_container_copy_construction(other._get_allocator()),
                       in_place_empty) {}

    WJR_CONSTEXPR20
    basic_vector(const basic_vector &other,
                 const allocator_type &al) noexcept(noexcept(basic_vector(other, al,
                                                                          in_place_empty)))
        : basic_vector(other, al, in_place_empty) {}

    WJR_CONSTEXPR20
    basic_vector(basic_vector &&other) noexcept(
        noexcept(basic_vector(std::move(other), std::move(other._get_allocator()), in_place_empty)))
        : basic_vector(std::move(other), std::move(other._get_allocator()), in_place_empty) {}

    /// @brief Move through the supplied allocator, taking compatible storage directly.
    /// @pre Allocators compare equal for deleted-move trivial-relocation values, or values with
    /// neither move construction nor an applicable allocator construction hook.
    WJR_CONSTEXPR20
    basic_vector(basic_vector &&other, const allocator_type &al) noexcept(
        std::is_nothrow_constructible_v<_Alty, const allocator_type &> &&
        (_Alty_traits::is_always_equal::value || !_can_move_elements) && _is_nothrow_take_storage)
        : basic_vector(al) {
        if constexpr (!_Alty_traits::is_always_equal::value) {
            if constexpr (!_can_move_elements) {
                WJR_ASSERT(_get_allocator() == other._get_allocator());
            } else if (_get_allocator() != other._get_allocator()) {
                _construct_n(other.size(), std::make_move_iterator(other.begin()),
                             std::make_move_iterator(other.end()));
                return;
            }
        }
        _take_storage(std::move(other));
    }

    template <legacy_iterator Iter>
    WJR_CONSTEXPR20 basic_vector(Iter first, Iter last, const allocator_type &al = allocator_type())
        : basic_vector(al) {
        _range_construct(wjr::_iter_base(first), wjr::_iter_base(last),
                         iterator_category_t<Iter>());
    }

    WJR_CONSTEXPR20 basic_vector(std::initializer_list<value_type> il,
                                 const allocator_type &al = allocator_type())
        : basic_vector(il.begin(), il.end(), al) {}

    WJR_CONSTEXPR20 ~basic_vector() noexcept { _destroy_and_deallocate(); }

    WJR_CONSTEXPR20 basic_vector &operator=(const basic_vector &other) noexcept(
        noexcept(storage_fn_type::copy_assign(std::declval<basic_vector &>(),
                                              std::declval<const basic_vector &>()))) {
        if (WJR_LIKELY(this != std::addressof(other))) {
            storage_fn_type::copy_assign(*this, other);
        }

        return *this;
    }

    WJR_CONSTEXPR20 basic_vector &operator=(basic_vector &&other) noexcept(
        noexcept(storage_fn_type::move_assign(std::declval<basic_vector &>(),
                                              std::declval<basic_vector &&>()))) {
        WJR_ASSERT(this != std::addressof(other));
        storage_fn_type::move_assign(*this, std::move(other));
        return *this;
    }

    WJR_CONSTEXPR20 basic_vector &operator=(std::initializer_list<value_type> il) {
        return assign(il);
    }

    /**
     * @brief Replace the elements with n copies of val.
     * @pre val does not refer to an element of this vector.
     * @details Allocation or element construction failure during growth preserves the old
     * storage and values. Assignment within existing storage may modify its prefix on failure.
     */
    WJR_CONSTEXPR20 basic_vector &assign(size_type n, const value_type &val) {
        _fill_assign(n, val);
        return *this;
    }

    template <legacy_iterator Iter>
    WJR_CONSTEXPR20 basic_vector &assign(Iter first, Iter last) {
        _range_assign(wjr::_iter_base(first), wjr::_iter_base(last), iterator_category_t<Iter>());
        return *this;
    }

    WJR_CONSTEXPR20 basic_vector &assign(std::initializer_list<value_type> il) {
        return assign(il.begin(), il.end());
    }

    /**
     * @brief Assign a C++20 range, reusing elements and capacity when possible.
     * @pre The source does not overlap this vector's live elements.
     * @details Single-pass sources are consumed once. Throwing element operations or source
     * iteration may modify the assigned prefix; all live elements remain owned.
     */
    template <detail::_container_compatible_range<value_type> Range>
    requires requires(value_type &dst, std::ranges::iterator_t<Range> src) { dst = *src; }
    WJR_CONSTEXPR20 void assign_range(Range &&range) {
        if constexpr (std::ranges::common_range<Range> &&
                      requires { typename iterator_category_t<std::ranges::iterator_t<Range>>; }) {
            assign(std::ranges::begin(range), std::ranges::end(range));
        } else {
            if constexpr (container_detail::countable_range<Range>) {
                const auto count = container_detail::checked_range_size<size_type>(
                    range, max_size(), "vector::assign_range: size overflow");
                clear_if_reserved(count);
            }
            auto first = std::ranges::begin(range);
            const auto last = std::ranges::end(range);
            size_type assigned = 0;
            const auto original_size = size();
            for (; assigned != original_size && first != last; ++assigned, ++first) {
                (*this)[assigned] = *first;
            }
            if (first == last) {
                _erase_at_end(data() + assigned);
            } else {
                for (; first != last; ++first) {
                    emplace_back(*first);
                }
            }
        }
    }

    /**
     * @brief Append a range; sized or forward sources need at most one allocation.
     * @pre The source does not overlap this vector's live elements.
     * @details Bulk construction cleans up its new prefix on failure. Unsized
     * single-pass input retains successfully appended elements if iteration fails.
     */
    template <detail::_container_compatible_range<value_type> Range>
    WJR_CONSTEXPR20 void append_range(Range &&range) {
        if constexpr (container_detail::countable_range<Range>) {
            const auto count = container_detail::checked_range_size<size_type>(
                range, max_size() - size(), "vector::append_range: size overflow");
            if (count != 0) {
                reserve(size() + count);
                wjr::uninitialized_copy_restrict_using_allocator(std::ranges::begin(range),
                                                                 std::ranges::end(range),
                                                                 end_unsafe(), _get_allocator());
                _get_size() += count;
            }
        } else {
            for (auto &&value : range) {
                emplace_back(std::forward<decltype(value)>(value));
            }
        }
    }

    WJR_CONSTEXPR20 pointer begin_unsafe() noexcept { return data(); }
    WJR_CONSTEXPR20 const_pointer begin_unsafe() const noexcept { return data(); }
    WJR_CONSTEXPR20 const_pointer cbegin_unsafe() const noexcept { return data(); }

    WJR_CONSTEXPR20 pointer end_unsafe() noexcept { return data() + size(); }
    WJR_CONSTEXPR20 const_pointer end_unsafe() const noexcept { return data() + size(); }
    WJR_CONSTEXPR20 const_pointer cend_unsafe() const noexcept { return end_unsafe(); }

    WJR_CONSTEXPR20 pointer buf_end_unsafe() noexcept { return data() + capacity(); }
    WJR_CONSTEXPR20 const_pointer buf_end_unsafe() const noexcept { return data() + capacity(); }
    WJR_CONSTEXPR20 const_pointer cbuf_end_unsafe() const noexcept { return buf_end_unsafe(); }

private:
    WJR_PURE WJR_CONSTEXPR20 iterator _make_iterator(const_pointer ptr) const noexcept {
        return iterator(const_cast<pointer>(ptr), this);
    }

    WJR_PURE WJR_CONSTEXPR20 pointer _get_pointer(iterator ptr) const noexcept {
        ptr.check_same_container(this);
        return wjr::to_address(ptr);
    }

    WJR_PURE WJR_CONSTEXPR20 pointer _get_pointer(const_iterator ptr) const noexcept {
        ptr.check_same_container(this);
        return const_cast<pointer>(wjr::to_address(ptr));
    }

public:
    WJR_CONSTEXPR20 iterator begin() noexcept { return _make_iterator(begin_unsafe()); }

    WJR_CONSTEXPR20 const_iterator begin() const noexcept { return _make_iterator(begin_unsafe()); }

    WJR_CONSTEXPR20 const_iterator cbegin() const noexcept { return begin(); }

    WJR_CONSTEXPR20 iterator end() noexcept { return _make_iterator(end_unsafe()); }

    WJR_CONSTEXPR20 const_iterator end() const noexcept { return _make_iterator(end_unsafe()); }

    WJR_CONSTEXPR20 const_iterator cend() const noexcept { return end(); }

    WJR_CONSTEXPR20 reverse_iterator rbegin() noexcept { return reverse_iterator(end()); }

    WJR_CONSTEXPR20 const_reverse_iterator crbegin() const noexcept { return rbegin(); }

    WJR_CONSTEXPR20 const_reverse_iterator rbegin() const noexcept {
        return const_reverse_iterator(end());
    }

    WJR_CONSTEXPR20 reverse_iterator rend() noexcept { return reverse_iterator(begin()); }

    WJR_CONSTEXPR20 const_reverse_iterator rend() const noexcept {
        return const_reverse_iterator(begin());
    }

    WJR_CONSTEXPR20 const_reverse_iterator crend() const noexcept { return rend(); }

    WJR_CONSTEXPR20 size_type size() const noexcept { return get_storage().size(); }

    WJR_CONSTEXPR20 void resize(const size_type new_size) { _resize(new_size, value_construct); }

    WJR_CONSTEXPR20 void resize(const size_type new_size, const value_type &val) {
        _resize(new_size, val);
    }

private:
    static constexpr bool _has_inline_buffer = requires(storage_type &s, size_type n) {
        { s._is_small() } noexcept;
        { storage_type::_is_small_capacity(n) } noexcept;
        { s._release_to_inline() } noexcept;
    };

    // MinGW GCC otherwise saves the heap path's registers even for an inline no-op.
#if defined(WJR_COMPILER_GCC) && defined(WJR_OS_WINDOWS)
    WJR_NOINLINE
#endif
    WJR_CONSTEXPR20 void _shrink_allocated()
    requires(is_reallocatable::value && !has_vector_storage_shrink_to_fit_v<storage_type>)
    {
        const size_type _size = size();
        if constexpr (_has_inline_buffer) {
            if (WJR_LIKELY(storage_type::_is_small_capacity(_size))) {
                // An empty allocation can always be released, even for throwing moves.
                if (!_is_nothrow_relocation && _size != 0)
                    return;
                auto &al = _get_allocator();
                auto heap = get_storage()._release_to_inline();
                if constexpr (_is_nothrow_relocation) {
                    uninitialized_relocate_n_restrict_using_allocator(heap.data(), _size, data(),
                                                                      al);
                }
                heap.deallocate(al);
                return;
            }
        } else if (_size == 0) {
            _deallocate();
            storage_type new_storage;
            _take_storage(new_storage);
            return;
        }

        // A remaining shrink stays on the heap. Avoid a full inline temporary.
        using shrink_storage =
            std::conditional_t<_has_inline_buffer, _grow_storage_type, storage_type>;
        if (_size < capacity()) {
            if constexpr (_is_nothrow_relocation && _is_nothrow_take_storage_impl<shrink_storage>) {
                auto &al = _get_allocator();
                shrink_storage new_storage;
                uninitialized_construct(new_storage, _size, _size);

                WJR_ASSUME(_size != 0);
                uninitialized_relocate_n_restrict_using_allocator(data(), _size, new_storage.data(),
                                                                  al);
                _deallocate_nonnull();
                _take_storage(new_storage);
            } else {
                if constexpr (!_has_inline_buffer &&
                              !std::is_same_v<_grow_storage_type, storage_type>) {
                    /** @note A nonbinding shrink must not risk a throwing transfer into SSO. */
                    const storage_type empty_storage;
                    if (_size <= empty_storage.capacity())
                        return;
                }
                _reallocate_guarded(_size);
            }
        }
    }

public:
    /// @brief Request smaller storage without changing the number of elements.
    /// @note Keep heap storage when relocation into the inline buffer could throw.
    WJR_INTRINSIC_CONSTEXPR20 void shrink_to_fit() {
        if constexpr (has_vector_storage_shrink_to_fit_v<storage_type>) {
            get_storage().shrink_to_fit();
        } else if constexpr (is_reallocatable::value) {
            if constexpr (_has_inline_buffer) {
                if (WJR_LIKELY(get_storage()._is_small()))
                    return;
            }
            _shrink_allocated();
        }
    }

    constexpr size_type capacity() const noexcept { return get_storage().capacity(); }

    constexpr bool empty() const noexcept {
        if constexpr (_storage_traits::has_empty) {
            return get_storage().empty();
        } else {
            return size() == 0;
        }
    }

    WJR_CONST constexpr static size_type get_growth_capacity(size_type old_capacity,
                                                             size_type new_size) noexcept {
        constexpr auto limit = std::numeric_limits<size_type>::max();
        const auto doubled = old_capacity > limit / 2 ? limit : old_capacity * 2;
        return std::max<size_type>(doubled, new_size);
    }

private:
    WJR_CONSTEXPR20 void _reserve_checked_impl(WJR_MAYBE_UNUSED size_type n) {
        if constexpr (is_reallocatable::value) {
            const size_type old_capacity = capacity();
            WJR_ASSERT_ASSUME_L2(old_capacity < n);
            auto &al = _get_allocator();
            const size_type old_size = size();
            const size_type new_capacity = get_growth_capacity(old_capacity, n);

            if constexpr (_is_nothrow_relocation &&
                          _is_nothrow_take_storage_impl<_grow_storage_type>) {
                _grow_storage_type new_storage;
                uninitialized_construct(new_storage, old_size, new_capacity);

                uninitialized_relocate_n_restrict_using_allocator(data(), old_size,
                                                                  new_storage.data(), al);

                _deallocate();
                _take_storage(new_storage);
            } else {
                _reallocate_guarded(new_capacity);
            }
        }
    }

    WJR_CONSTEXPR20 void _reserve_impl(size_type n) {
        if constexpr (is_reallocatable::value) {
            const size_type old_capacity = capacity();
            if (WJR_UNLIKELY(old_capacity < n)) {
                _reserve_checked_impl(n);
            }
        } else {
            WJR_ASSERT(n <= capacity());
        }
    }

    WJR_CONSTEXPR20 void _empty_reserve_checked_impl(size_type n) {
        if constexpr (is_reallocatable::value) {
            const size_type old_capacity = capacity();
            WJR_ASSERT_ASSUME_L2(old_capacity < n);
            const size_type new_capacity = get_growth_capacity(old_capacity, n);

            _grow_storage_type new_storage;
            uninitialized_construct(new_storage, 0, new_capacity);

            _deallocate();
            _take_storage(new_storage);
        }
    }

    WJR_CONSTEXPR20 void _empty_reserve_impl(size_type n) {
        if constexpr (is_reallocatable::value) {
            const size_type old_capacity = capacity();
            if (WJR_UNLIKELY(old_capacity < n)) {
                _empty_reserve_checked_impl(n);
            }
        } else {
            WJR_ASSERT(n <= capacity());
        }
    }

public:
    WJR_CONSTEXPR20 void reserve(size_type n) {
        if WJR_BUILTIN_CONSTANT_CONSTEXPR (WJR_BUILTIN_CONSTANT_P_TRUE(empty())) {
            _empty_reserve_impl(n);
            return;
        }

        _reserve_impl(n);
    }

    WJR_CONSTEXPR20 reference operator[](size_type pos) noexcept {
#if WJR_HAS_DEBUG(CONTIGUOUS_ITERATOR_CHECKER)
        WJR_CHECK(pos < size(), "basic_vector::operator[]: out of range");
#endif
        return data()[pos];
    }

    WJR_CONSTEXPR20 const_reference operator[](size_type pos) const noexcept {
#if WJR_HAS_DEBUG(CONTIGUOUS_ITERATOR_CHECKER)
        WJR_CHECK(pos < size(), "basic_vector::operator[]: out of range");
#endif
        return data()[pos];
    }

    WJR_CONSTEXPR20 reference at(size_type pos) {
        if (WJR_UNLIKELY(pos >= size())) {
            WJR_THROW(std::out_of_range("basic_vector::at"));
        }

        return data()[pos];
    }

    WJR_CONSTEXPR20 const_reference at(size_type pos) const {
        if (WJR_UNLIKELY(pos >= size())) {
            WJR_THROW(std::out_of_range("basic_vector::at"));
        }

        return data()[pos];
    }

    WJR_CONSTEXPR20 reference front() noexcept {
#if WJR_HAS_DEBUG(CONTIGUOUS_ITERATOR_CHECKER)
        WJR_CHECK(!empty(), "basic_vector::front: empty");
#endif
        return *data();
    }

    WJR_CONSTEXPR20 const_reference front() const noexcept {
#if WJR_HAS_DEBUG(CONTIGUOUS_ITERATOR_CHECKER)
        WJR_CHECK(!empty(), "basic_vector::front: empty");
#endif
        return *data();
    }

    WJR_CONSTEXPR20 reference back() noexcept {
#if WJR_HAS_DEBUG(CONTIGUOUS_ITERATOR_CHECKER)
        WJR_CHECK(!empty(), "basic_vector::back: empty");
#endif
        return *(end_unsafe() - 1);
    }

    WJR_CONSTEXPR20 const_reference back() const noexcept {
#if WJR_HAS_DEBUG(CONTIGUOUS_ITERATOR_CHECKER)
        WJR_CHECK(!empty(), "basic_vector::back: empty");
#endif
        return *(end_unsafe() - 1);
    }

    constexpr pointer data() noexcept { return get_storage().data(); }
    constexpr const_pointer data() const noexcept { return get_storage().data(); }
    constexpr const_pointer cdata() const noexcept { return data(); }

private:
    constexpr pointer _append_end() noexcept {
        if constexpr (requires { get_storage()._append_end(); }) {
            return get_storage()._append_end();
        } else {
            return end_unsafe();
        }
    }

    constexpr pointer _append_limit() noexcept {
        if constexpr (requires { get_storage()._append_limit(); }) {
            return get_storage()._append_limit();
        } else {
            return buf_end_unsafe();
        }
    }

    template <typename... Args>
    WJR_INTRINSIC_CONSTEXPR20 reference _construct_back(pointer last, Args &&...args) {
        wjr::uninitialized_construct_using_allocator(last, _get_allocator(),
                                                     std::forward<Args>(args)...);
        ++_get_size();
        return *last;
    }

public:
    template <typename... Args>
    WJR_CONSTEXPR20 reference emplace_back(Args &&...args) {
        const pointer last = _append_end();
        if (WJR_LIKELY(last != _append_limit())) {
            return _construct_back(last, std::forward<Args>(args)...);
        }
        _realloc_insert_at_end(std::forward<Args>(args)...);
        return back();
    }

    /**
     * @brief Construct one element in existing storage and return its reference.
     * @pre size() < capacity(). The vector never grows during this operation.
     * @throws Propagates construction failures without advancing the size.
     * @details Constant time, one allocator-aware construction.
     */
    template <typename... Args>
    requires(std::is_constructible_v<value_type, Args...> ||
             !is_trivially_allocator_construct_v<_Alty, value_type, Args...>)
    WJR_CONSTEXPR20 reference unchecked_emplace_back(Args &&...args) {
        const pointer last = _append_end();
        const pointer limit = _append_limit();
        WJR_ASSERT_ASSUME_L2(last != limit);
        return _construct_back(last, std::forward<Args>(args)...);
    }

    /// @brief Copy into reserved storage. Same contract as unchecked_emplace_back(val).
    /// @pre size() < capacity().
    WJR_CONSTEXPR20 reference unchecked_push_back(const value_type &val)
    requires requires { unchecked_emplace_back(val); }
    {
        return unchecked_emplace_back(val);
    }

    /// @brief Move into reserved storage. Same contract as unchecked_emplace_back(std::move(val)).
    /// @pre size() < capacity().
    WJR_CONSTEXPR20 reference unchecked_push_back(value_type &&val)
    requires requires { unchecked_emplace_back(std::move(val)); }
    {
        return unchecked_emplace_back(std::move(val));
    }

    WJR_CONSTEXPR20 void push_back(const value_type &val) { emplace_back(val); }
    WJR_CONSTEXPR20 void push_back(value_type &&val) { emplace_back(std::move(val)); }

    WJR_CONSTEXPR20 void pop_back() noexcept {
        const size_type _size = --_get_size();
        destroy_at_using_allocator(data() + _size, _get_allocator());
    }

    template <typename... Args>
    WJR_CONSTEXPR20 iterator emplace(const_iterator pos, Args &&...args) {
        return _emplace_aux(_get_pointer(pos), std::forward<Args>(args)...);
    }

    WJR_CONSTEXPR20 iterator insert(const_iterator pos, const value_type &val) {
        return emplace(pos, val);
    }

    WJR_CONSTEXPR20 iterator insert(const_iterator pos, value_type &&val) {
        return emplace(pos, std::move(val));
    }

    WJR_CONSTEXPR20 iterator insert(const_iterator pos, std::initializer_list<value_type> il) {
        return insert(pos, il.begin(), il.end());
    }

    WJR_CONSTEXPR20 iterator insert(const_iterator pos, size_type n, const value_type &val) {
        const auto old_pos = static_cast<size_type>(pos - cbegin());
        _fill_insert(data() + old_pos, n, val);
        return begin() + old_pos;
    }

    template <legacy_iterator Iter>
    WJR_CONSTEXPR20 iterator insert(const_iterator pos, Iter first, Iter last) {
        const auto old_pos = static_cast<size_type>(pos - cbegin());
        _range_insert(data() + old_pos, wjr::_iter_base(first), wjr::_iter_base(last),
                      iterator_category_t<Iter>());
        return begin() + old_pos;
    }

    /**
     * @brief Insert a C++20 range before pos and return its first element's position.
     * @pre pos belongs to this vector and the source does not overlap its live elements.
     * @details Sized/forward sources grow at most once. Unsized input is consumed once,
     * appending before rotating the suffix. On failure all live elements remain owned;
     * throwing moves/assignment may change values, and input failure may leave an appended prefix.
     */
    template <vector_detail::insertable_range<value_type> Range>
    WJR_CONSTEXPR20 iterator insert_range(const_iterator pos, Range &&range) {
        const auto offset = static_cast<size_type>(pos - cbegin());
        if constexpr (container_detail::countable_range<Range>) {
            const auto count = container_detail::checked_range_size<size_type>(
                range, max_size() - size(), "vector::insert_range: size overflow");
            if (count != 0) {
                auto first = [&] {
                    if constexpr (std::copy_constructible<std::ranges::iterator_t<Range>>)
                        return wjr::_iter_base(std::ranges::begin(range));
                    else
                        return std::ranges::begin(range);
                }();
                _range_insert_n<decltype(first)>(data() + offset, first, count);
            }
        } else {
            const auto original_size = size();
            auto first = std::ranges::begin(range);
            const auto last = std::ranges::end(range);
            for (; first != last;) {
                if (size() == max_size()) {
                    WJR_THROW(std::length_error("vector::insert_range: size overflow"));
                }
                _range_insert_n<decltype(first)>(end_unsafe(), first, 1);
            }
            if (offset != original_size && size() != original_size)
                std::rotate(data() + offset, data() + original_size, end_unsafe());
        }
        return begin() + offset;
    }

    WJR_CONSTEXPR20 iterator erase(const_iterator pos) noexcept(
        std::is_nothrow_move_assignable_v<value_type>) /* strengthened */ {
        return _erase(_get_pointer(pos));
    }

    WJR_CONSTEXPR20 iterator erase(const_iterator first, const_iterator last) noexcept(
        std::is_nothrow_move_assignable_v<value_type>) /* strengthened */ {
        return _erase(_get_pointer(first), _get_pointer(last));
    }

    WJR_CONSTEXPR20 void
    swap(basic_vector &other) noexcept(noexcept(storage_fn_type::swap(*this, other))) {
        if (WJR_LIKELY(this != std::addressof(other))) {
            storage_fn_type::swap(*this, other);
        }
    }

    WJR_CONSTEXPR20 void clear() noexcept {
        _erase_at_end(data());
        _assume_empty();
    }

    WJR_CONSTEXPR20 allocator_type &get_allocator() noexcept { return _get_allocator(); }
    WJR_CONSTEXPR20 const allocator_type &get_allocator() const noexcept {
        return _get_allocator();
    }

    WJR_CONST static size_type max_size() noexcept { return std::numeric_limits<size_type>::max(); }

    // extension

    WJR_CONSTEXPR20 basic_vector(size_type n, default_construct_t,
                                 const allocator_type &al = allocator_type())
        : basic_vector(al) {
        _construct_n(n, default_construct);
    }

    WJR_CONSTEXPR20 basic_vector(size_type n, in_place_reserve_t,
                                 const allocator_type &al = allocator_type())
        : basic_vector(al) {
        if (WJR_LIKELY(n != 0)) {
            uninitialized_construct(0, n);
        }
    }

    WJR_CONSTEXPR20 basic_vector(storage_type &&other, const allocator_type &al = allocator_type())
        : basic_vector(al) {
        take_storage(other);
    }

    template <typename Range>
    requires(detail::_container_compatible_range<Range, value_type>)
    WJR_CONSTEXPR20 basic_vector(wjr::from_range_t, Range &&rg,
                                 const allocator_type &al = allocator_type())
        : basic_vector(al) {
        if constexpr (container_detail::countable_range<Range>) {
            const auto n = container_detail::checked_range_size<size_type>(
                rg, max_size(), "vector::from_range: size overflow");
            _construct_n(n, std::ranges::begin(rg), std::ranges::end(rg));
        } else {
            auto _first = std::ranges::begin(rg);
            const auto _last = std::ranges::end(rg);
            for (; _first != _last; ++_first)
                emplace_back(*_first);
        }
    }

    WJR_CONSTEXPR20 basic_vector &operator=(storage_type &&other) {
        if (std::addressof(get_storage()) == std::addressof(other)) {
            return *this;
        }

        _release_before_copy();
        take_storage(other);
        return *this;
    }

private:
    WJR_CONSTEXPR20 void _clear_if_reserved_impl(size_type n) {
        if constexpr (is_reallocatable::value) {
            const size_type old_capacity = capacity();
            if (WJR_UNLIKELY(old_capacity < n)) {
                const size_type new_capacity = get_growth_capacity(old_capacity, n);

                _grow_storage_type new_storage;
                uninitialized_construct(new_storage, 0, new_capacity);

                _destroy_and_deallocate();
                _take_storage(new_storage);

                _assume_empty();
            }
        } else {
            WJR_ASSERT(n <= capacity());
        }
    }

public:
    /**
     * @brief clear() if capacity() < new_capacity.
     *
     * @details Useful when old data unused. If reserved, this function won't
     * move any old data to new pointer. This is also very useful when the move
     * constructor is deleted.
     */
    WJR_CONSTEXPR20 void clear_if_reserved(size_type n) {
        if WJR_BUILTIN_CONSTANT_CONSTEXPR (WJR_BUILTIN_CONSTANT_P_TRUE(empty())) {
            _empty_reserve_impl(n);
            return;
        }

        _clear_if_reserved_impl(n);
    }

    /**
     * @brief reserve when capacity() < n
     * @details Fast-path check capacity and then reserve.
     *
     */
    WJR_CONSTEXPR20 void _reserve_unchecked(size_type n) { _reserve_checked_impl(n); }

    WJR_CONSTEXPR20 void resize(const size_type new_size, default_construct_t) {
        _resize(new_size, default_construct);
    }

    WJR_CONSTEXPR20 void push_back(default_construct_t) { emplace_back(default_construct); }

private:
    template <typename Op>
    size_type _write_buffer(size_type offset, size_type bound, Op &&op) noexcept {
        pointer first = data() + offset;
        // Start lifetimes even in inline storage. Default initialization leaves bytes untouched.
        if (bound != 0) {
            std::uninitialized_default_construct_n(first, bound);
        }
        const auto count = std::invoke(std::forward<Op>(op), pointer(first), size_type(bound));
        const auto written = static_cast<size_type>(count);
        if constexpr (std::is_signed_v<decltype(count)>) {
            WJR_ASSERT_ASSUME_L2(count >= 0);
        }
        WJR_ASSERT_ASSUME_L2(written <= bound);
        if (written != bound) {
            std::destroy_n(first + written, bound - written);
        }
        _get_size() = offset + written;
        return written;
    }

public:
    /**
     * @brief Replace the contents using one nonthrowing call to op(data(), capacity()).
     * @pre Write only inside the supplied buffer, initialize the returned prefix and return
     * a count in [0, capacity()]. Do not reenter the vector or retain the pointer after the call.
     * @return The new size. A zero capacity still invokes op once.
     * @details No allocation or zero fill. All prior element references are invalidated.
     */
    template <typename Op>
    requires vector_detail::buffer_writer<Op, value_type, size_type, storage_type>
    size_type overwrite_buffer(Op &&op) noexcept {
        return _write_buffer(0, capacity(), std::forward<Op>(op));
    }

    /**
     * @brief Append up to bound elements using one nonthrowing call to op(tail, bound).
     * @pre Follow the overwrite_buffer writer contract for the supplied tail only.
     * @return Number appended. The original prefix is preserved.
     * @throws std::length_error if the bound cannot fit, or propagates allocation failure
     * before invoking the writer.
     * @details No allocation with enough spare capacity. Growth invalidates all references.
     */
    template <typename Op>
    requires vector_detail::buffer_writer<Op, value_type, size_type, storage_type>
    size_type append_and_overwrite(size_type bound, Op &&op) {
        const size_type offset = size();
        if (WJR_UNLIKELY(bound > capacity() - offset)) {
            if constexpr (is_reallocatable::value) {
                const auto limit = std::min<size_type>(std::numeric_limits<difference_type>::max(),
                                                       _Alty_traits::max_size(_get_allocator()));
                if (bound > limit - offset) {
                    WJR_THROW(std::length_error("vector::append_and_overwrite: size overflow"));
                }
                _reserve_checked_impl(offset + bound);
            } else {
                WJR_THROW(std::length_error("vector::append_and_overwrite: insufficient capacity"));
            }
        }
        return _write_buffer(offset, bound, std::forward<Op>(op));
    }

    WJR_CONSTEXPR20 basic_vector &append(const value_type &val) {
        emplace_back(val);
        return *this;
    }

    WJR_CONSTEXPR20 basic_vector &append(value_type &&val) {
        emplace_back(std::move(val));
        return *this;
    }

    WJR_CONSTEXPR20 basic_vector &append(default_construct_t) {
        emplace_back(default_construct);
        return *this;
    }

    WJR_CONSTEXPR20 basic_vector &append(const size_type n, const value_type &val) {
        _append(n, val);
        return *this;
    }

    WJR_CONSTEXPR20 basic_vector &append(const size_type n, default_construct_t) {
        _append(n, default_construct);
        return *this;
    }

    template <legacy_iterator Iter>
    WJR_CONSTEXPR20 basic_vector &append(Iter first, Iter last) {
        _range_append(wjr::_iter_base(first), wjr::_iter_base(last), iterator_category_t<Iter>());
        return *this;
    }

    WJR_CONSTEXPR20 basic_vector &append(std::initializer_list<value_type> il) {
        return append(il.begin(), il.end());
    }

    /**
     * @brief Pop n elements from the end
     *
     */
    WJR_CONSTEXPR20 basic_vector &chop(const size_type n) {
        _erase_at_end(end_unsafe() - n);
        return *this;
    }

    /**
     * @brief Truncate the size to n
     *
     */
    WJR_CONSTEXPR20 basic_vector &truncate(const size_type n) { return chop(size() - n); }

    template <legacy_iterator Iter>
    WJR_CONSTEXPR20 basic_vector &replace(const_iterator from, const_iterator to, Iter first,
                                          Iter last) {
        _range_replace(_get_pointer(from), _get_pointer(to), wjr::_iter_base(first),
                       wjr::_iter_base(last), iterator_category_t<Iter>());
        return *this;
    }

    WJR_CONSTEXPR20 basic_vector &replace(const_iterator from, const_iterator to, const size_type n,
                                          const value_type &val) {
        _fill_replace(_get_pointer(from), _get_pointer(to), n, val);
        return *this;
    }

    /**
     * @brief Replace [from, to) with the elements of a C++20 range.
     * @pre The positions are ordered and belong to this vector. The source does not overlap
     * this vector's live elements. Fixed-capacity storage has room for the result.
     * @details Known counts grow at most once. Unsized input is consumed once without a
     * temporary container. On failure values can be modified, but every live element remains
     * owned; input failure may leave a completed tail appended before its final rotation.
     */
    template <vector_detail::insertable_range<value_type> Range>
    WJR_CONSTEXPR20 basic_vector &replace_range(const_iterator from, const_iterator to,
                                                Range &&range) {
        auto *const old_first = _get_pointer(from);
        auto *const old_last = _get_pointer(to);
        const auto removed = static_cast<size_type>(old_last - old_first);
        if constexpr (container_detail::countable_range<Range>) {
            const auto count = container_detail::checked_range_size<size_type>(
                range, max_size() - (size() - removed), "vector::replace_range: size overflow");
            auto first = [&] {
                if constexpr (std::copy_constructible<std::ranges::iterator_t<Range>>)
                    return wjr::_iter_base(std::ranges::begin(range));
                else
                    return std::ranges::begin(range);
            }();
            _replace_range_n<decltype(first)>(old_first, old_last, first, count);
        } else {
            const auto original_size = size();
            const auto last_offset = static_cast<size_type>(old_last - data());
            auto output = old_first;
            auto first = std::ranges::begin(range);
            const auto last = std::ranges::end(range);
            for (; output != old_last && first != last; ++output, (void)++first)
                *output = *first;
            if (first == last) {
                if (output != old_last) {
                    const auto tail_size = static_cast<size_type>(end_unsafe() - old_last);
                    std::move(old_last, end_unsafe(), output);
                    _erase_at_end(output + tail_size);
                }
            } else {
                for (; first != last;) {
                    if (size() == max_size()) {
                        WJR_THROW(std::length_error("vector::replace_range: size overflow"));
                    }
                    _range_insert_n<decltype(first)>(end_unsafe(), first, 1);
                }
                if (last_offset != original_size && size() != original_size)
                    std::rotate(data() + last_offset, data() + original_size, end_unsafe());
            }
        }
        return *this;
    }

    WJR_CONSTEXPR20 storage_type &get_storage() noexcept { return m_pair.second(); }

    WJR_CONSTEXPR20 const storage_type &get_storage() const noexcept { return m_pair.second(); }

    template <typename S>
    WJR_CONSTEXPR20 void take_storage(S &other) noexcept(_is_nothrow_take_storage_impl<S>) {
        get_storage().take_storage(other, _get_allocator());
    }

    template <typename S>
    WJR_CONSTEXPR20 void uninitialized_construct(S &other, size_type siz, size_type cap) noexcept(
        _storage_traits::template nothrow_construct<S>) {
        WJR_ASSERT_ASSUME(cap != 0);
        get_storage().uninitialized_construct(other, siz, cap, _get_allocator());
    }

    WJR_CONSTEXPR20 void
    uninitialized_construct(size_type siz,
                            size_type cap) noexcept(_is_nothrow_uninitialized_construct) {
        uninitialized_construct(get_storage(), siz, cap);
    }

private:
    WJR_CONSTEXPR20 void
    _deallocate() noexcept(noexcept(get_storage().deallocate(this->_get_allocator()))) {
        get_storage().deallocate(_get_allocator());
    }

    WJR_CONSTEXPR20 void _destroy() noexcept(std::is_nothrow_destructible_v<value_type>) {
        if WJR_BUILTIN_CONSTANT_CONSTEXPR (WJR_BUILTIN_CONSTANT_P_TRUE(empty())) {
            return;
        }

        destroy_using_allocator(begin_unsafe(), end_unsafe(), _get_allocator());
    }

    template <typename S>
    requires(vector_detail::storage_capabilities<S>::has_destroy_and_deallocate)
    WJR_CONSTEXPR20 void _destroy_and_deallocate_impl() noexcept(
        noexcept(get_storage().destroy_and_deallocate(this->_get_allocator()))) {
        get_storage().destroy_and_deallocate(_get_allocator());
    }

    template <typename S>
    requires(!vector_detail::storage_capabilities<S>::has_destroy_and_deallocate)
    WJR_CONSTEXPR20 void _destroy_and_deallocate_impl() noexcept(noexcept(this->_destroy()) &&
                                                                 noexcept(this->_deallocate())) {
        _destroy();
        _deallocate();
    }

    // member function for container_fn (START)

    WJR_CONSTEXPR20 _Alty &_get_allocator() noexcept { return m_pair.first(); }
    WJR_CONSTEXPR20 const _Alty &_get_allocator() const noexcept { return m_pair.first(); }

    WJR_CONSTEXPR20 void
    _destroy_and_deallocate() noexcept(noexcept(_destroy_and_deallocate_impl<storage_type>())) {
        _destroy_and_deallocate_impl<storage_type>();
    }

    WJR_CONSTEXPR20 void _release_before_copy() noexcept(noexcept(_destroy_and_deallocate())) {
        _destroy_and_deallocate();
        storage_type new_storage;
        _take_storage(new_storage);
    }

    WJR_CONSTEXPR20 void _copy_element(const basic_vector &other) {
        assign(other.begin_unsafe(), other.end_unsafe());
    }

    WJR_CONSTEXPR20 void _take_storage(basic_vector &&other) noexcept(_is_nothrow_take_storage) {
        _take_storage(other.get_storage());
    }

    WJR_CONSTEXPR20 void _destroy_and_move_element(basic_vector &&other) {
        // clear but not deallocate
        clear();
        assign(std::make_move_iterator(other.begin_unsafe()),
               std::make_move_iterator(other.end_unsafe()));
    }

    WJR_CONSTEXPR20 void _swap_storage(basic_vector &other) noexcept(_is_nothrow_swap_storage) {
        get_storage().swap_storage(other.get_storage(), _get_allocator());
    }

    // member function for container_fn (END)

    template <typename S>
    requires(vector_detail::storage_capabilities<S>::has_deallocate_nonnull)
    WJR_CONSTEXPR20 void _deallocate_nonnull_impl() noexcept(
        noexcept(get_storage().deallocate_nonnull(_get_allocator()))) {
        get_storage().deallocate_nonnull(_get_allocator());
    }

    template <typename S>
    requires(!vector_detail::storage_capabilities<S>::has_deallocate_nonnull)
    WJR_CONSTEXPR20 void _deallocate_nonnull_impl() noexcept(noexcept(_deallocate())) {
        _deallocate();
    }

    WJR_CONSTEXPR20 void
    _deallocate_nonnull() noexcept(noexcept(_deallocate_nonnull_impl<storage_type>())) {
        _deallocate_nonnull_impl<storage_type>();
    }

    constexpr _get_size_t _get_size() noexcept { return get_storage().size(); }

    void _assume_empty() noexcept {
        WJR_IGNORE_WASSUME_BEGIN
        if constexpr (_storage_traits::has_empty) {
            WJR_ASSUME(get_storage().empty());
        }
        WJR_ASSUME(get_storage().size() == 0);
        WJR_IGNORE_WASSUME_END
    }

    template <typename S>
    WJR_CONSTEXPR20 void _take_storage(S &other) noexcept(_is_nothrow_take_storage_impl<S>) {
        take_storage(other);
    }

    WJR_NORETURN WJR_CONSTEXPR20 void
    _unreallocatable_unreachable(WJR_MAYBE_UNUSED size_type new_capacity) const {
        WJR_ASSERT_L1(new_capacity <= capacity(),
                      "new_capacity must be less than or equal to capacity if the "
                      "storage is not reallocatable.\nnew_capacity = ",
                      new_capacity, ", capacity = ", capacity());
        WJR_UNREACHABLE();
    }

    template <typename Iter, typename Sentinel>
    WJR_CONSTEXPR20 void _construct_n(const size_type n, Iter first, Sentinel last) {
        if (WJR_LIKELY(n != 0)) {
            auto &al = _get_allocator();
            uninitialized_construct(n, n);
            _construction_rollback rollback(*this);
            wjr::uninitialized_copy_restrict_using_allocator(std::move(first), std::move(last),
                                                             data(), al);
            rollback.release();
        }
    }

    template <typename Iter>
    WJR_CONSTEXPR20 void _range_construct(Iter first, Iter last, std::input_iterator_tag) {
        for (; first != last; ++first) {
            emplace_back(*first);
        }
    }

    template <typename Iter>
    WJR_CONSTEXPR20 void _range_construct(Iter first, Iter last, std::forward_iterator_tag) {
        const auto n = static_cast<size_type>(std::distance(first, last));
        _construct_n(n, first, last);
    }

    WJR_CONSTEXPR20 void _erase_at_end(pointer pos) noexcept {
        const pointer _begin = data();
        const pointer _end = end_unsafe();
        WJR_ASSERT_L2(pos >= _begin && pos <= _end, "pos must be in the range of [begin(), end()]");
        const auto new_size = static_cast<size_type>(pos - _begin);
        destroy_using_allocator(_begin + new_size, _end, _get_allocator());
        _get_size() = new_size;
    }

    WJR_CONSTEXPR20 iterator
    _erase(pointer pos) noexcept(std::is_nothrow_move_assignable_v<value_type>) {
        const pointer _end = end_unsafe();
        if (pos + 1 != _end) {
            std::move(pos + 1, _end, pos);
        }

        destroy_at_using_allocator(_end - 1, _get_allocator());
        --_get_size();
        return _make_iterator(pos);
    }

    WJR_CONSTEXPR20 iterator
    _erase(pointer first, pointer last) noexcept(std::is_nothrow_move_assignable_v<value_type>) {
        const pointer _end = end_unsafe();
        if (WJR_LIKELY(first != last)) {
            if (last != _end) {
                std::move(last, _end, first);
            }

            _erase_at_end(_end - (last - first));
        }

        return _make_iterator(first);
    }

    template <typename Iter>
    WJR_CONSTEXPR20 void _range_insert(pointer pos, Iter first, Iter last,
                                       std::input_iterator_tag) {
        if (pos == end_unsafe()) {
            _range_append(first, last, std::input_iterator_tag());
        } else if (first != last) {
            basic_vector tmp(first, last, _get_allocator());
            _range_insert(pos, tmp.begin_unsafe(), tmp.end_unsafe(), std::forward_iterator_tag());
        }
    }

    template <typename Iter>
    WJR_CONSTEXPR20 void _range_insert(pointer pos, Iter first, Iter last,
                                       std::forward_iterator_tag) {
        if (WJR_UNLIKELY(first == last)) {
            return;
        }

        const auto n = static_cast<size_type>(std::distance(first, last));
        _range_insert_n<Iter>(pos, first, n);
    }

    template <typename Iter>
    WJR_CONSTEXPR20 pointer _construct_range_n(Iter &first, size_type n, pointer output) noexcept(
        std::is_pointer_v<Iter> && std::is_pointer_v<pointer> &&
        std::is_nothrow_constructible_v<value_type, iterator_reference_t<Iter>> &&
        is_trivially_allocator_construct_v<_Alty, value_type, iterator_reference_t<Iter>> &&
        is_trivially_allocator_destroy_v<_Alty, value_type>) {
        auto &al = _get_allocator();
        if constexpr (std::is_pointer_v<Iter>) {
            const auto result =
                wjr::uninitialized_copy_n_restrict_using_allocator(first, n, output, al);
            first += n;
            return result;
        } else {
            _uninitialized_rollback<pointer, _Alty> rollback(output, &al);
            auto &current = rollback.current();
            for (; n != 0; --n, (void)++current, (void)++first)
                wjr::uninitialized_construct_using_allocator(current, al, *first);
            rollback.release();
            return current;
        }
    }

    template <typename Iter>
    WJR_CONSTEXPR20 static void _assign_range_n(Iter &first, size_type n, pointer output) noexcept(
        std::is_pointer_v<Iter> && std::is_pointer_v<pointer> &&
        std::is_nothrow_assignable_v<value_type &, iterator_reference_t<Iter>>) {
        if constexpr (std::is_pointer_v<Iter>) {
            std::copy_n(first, n, output);
            first += n;
        } else {
            for (; n != 0; --n, (void)++output, (void)++first)
                *output = *first;
        }
    }

    WJR_CONSTEXPR20 pointer _move_range_n(pointer first, size_type n, pointer output) noexcept(
        std::is_pointer_v<pointer> && std::is_nothrow_move_constructible_v<value_type> &&
        is_trivially_allocator_construct_v<_Alty, value_type, value_type &&> &&
        is_trivially_allocator_destroy_v<_Alty, value_type>) {
        return wjr::uninitialized_move_n_restrict_using_allocator(first, n, output,
                                                                  _get_allocator());
    }

    template <typename Iter>
    using _insertion_cursor = std::conditional_t<std::is_pointer_v<Iter>, Iter, Iter &>;

    template <typename Iter>
    WJR_CONSTEXPR20 void _range_insert_n(pointer pos, _insertion_cursor<Iter> first, size_type n) {

        auto &al = _get_allocator();
        const pointer _begin = data();
        const pointer _end = end_unsafe();
        const pointer _buf_end = buf_end_unsafe();

        const auto _rest = static_cast<size_type>(_buf_end - _end);

        if (WJR_LIKELY(_rest >= n)) {
            if constexpr (_can_shift_by_relocation &&
                          std::is_same_v<remove_cvref_t<iterator_reference_t<Iter>>, value_type> &&
                          is_trivially_allocator_construct_v<_Alty, value_type,
                                                             iterator_reference_t<Iter>>) {
                if (!std::is_constant_evaluated() && pos != _end) {
                    const auto bytes = static_cast<size_type>(_end - pos) * sizeof(value_type);
                    std::memmove(pos + n, pos, bytes);
                    WJR_TRY { _construct_range_n(first, n, pos); }
                    WJR_CATCH(...) {
                        std::memmove(pos, pos + n, bytes);
                        WJR_XTHROW;
                    }
                    _get_size() += n;
                    return;
                }
            }
            const auto _elements_after = static_cast<size_type>(_end - pos);
            if (_elements_after >= n) {
                _uninitialized_rollback<pointer, _Alty> rollback(_end, &al);
                _move_range_n(_end - n, n, _end);
                rollback.current() = _end + n;
                std::move_backward(pos, _end - n, _end);
                _assign_range_n(first, n, pos);
                _get_size() += n;
                rollback.release();
            } else {
                _uninitialized_rollback<pointer, _Alty> rollback(pos + n, &al);
                _move_range_n(pos, _elements_after, pos + n);
                rollback.current() = _end + n;
                _assign_range_n(first, _elements_after, pos);
                _construct_range_n(first, n - _elements_after, _end);
                _get_size() += n;
                rollback.release();
            }
        } else {
            if constexpr (is_reallocatable::value) {
                const auto old_size = static_cast<size_type>(_end - _begin);
                const auto old_pos = static_cast<size_type>(pos - _begin);
                const size_type new_capacity = get_growth_capacity(capacity(), old_size + n);

                // Keep the counted cursor in this frame. Forwarding it through a growth
                // callback can inhibit inlining of the construction loop.
                _grow_storage_type new_storage;
                uninitialized_construct(new_storage, old_size + n, new_capacity);

                const pointer _new_begin = new_storage.data();
                constexpr bool needs_rollback =
                    !noexcept(_construct_range_n(first, n, _new_begin)) ||
                    !noexcept(_move_range_n(_begin, old_pos, _new_begin)) ||
                    !std::is_nothrow_destructible_v<value_type> ||
                    !_is_nothrow_take_storage_impl<_grow_storage_type>;
                _allocation_guard<needs_rollback> allocation(&new_storage, _growth_deleter{&al});
                _uninitialized_rollback<pointer, _Alty> inserted(_new_begin + old_pos, &al);
                _uninitialized_rollback<pointer, _Alty> prefix(_new_begin, &al);
                inserted.current() = _construct_range_n(first, n, _new_begin + old_pos);
                _move_range_n(_begin, old_pos, _new_begin);
                prefix.current() = _new_begin + old_pos;
                _move_range_n(pos, old_size - old_pos, _new_begin + old_pos + n);

                _destroy_and_deallocate();
                _take_storage(new_storage);
                prefix.release();
                inserted.release();
                allocation.release();
            } else {
                _unreallocatable_unreachable(size() + n);
            }
        }
    }

    struct _append_growth {};
    struct _insert_growth {
        explicit constexpr _insert_growth(size_type pos) noexcept : position(pos) {}
        size_type position;
    };
    struct _replace_growth {
        constexpr _replace_growth(size_type pos, size_type count) noexcept
            : position(pos), removed(count) {}
        size_type position;
        size_type removed;
    };

    // Pass offsets as scalars so a non-inlined call need not materialize a multiword
    // argument. The operation type fixes the meaning and number of offsets.
    /** @brief Construct incoming values before moving any aliased source elements. */
    template <typename Operation, bool NothrowIncoming, typename Construct, typename... Args>
    WJR_CONSTEXPR20 void _grow(size_type n, size_type new_capacity, Construct &&construct,
                               Args... args) {
        [[maybe_unused]] const Operation op{args...};
        constexpr bool appending = std::is_same_v<Operation, _append_growth>;
        constexpr bool replacing = std::is_same_v<Operation, _replace_growth>;
        static_assert(appending || replacing || std::is_same_v<Operation, _insert_growth>);
        auto &al = _get_allocator();
        const auto old_size = size();
        size_type position = old_size;
        size_type removed = 0;
        if constexpr (!appending) {
            position = op.position;
        }
        if constexpr (replacing) {
            removed = op.removed;
        }
        const auto new_size = old_size - removed + n;
        const pointer old_begin = data();
        const pointer old_end = old_begin + old_size;
        _grow_storage_type new_storage;
        uninitialized_construct(new_storage, new_size, new_capacity);

        constexpr bool can_relocate = _is_nothrow_relocation &&
                                      _is_nothrow_take_storage_impl<_grow_storage_type> &&
                                      (!replacing || std::is_nothrow_destructible_v<value_type>);
        constexpr bool needs_rollback = !NothrowIncoming || !can_relocate;
        using element_guard =
            std::conditional_t<!can_relocate, _uninitialized_rollback<pointer, _Alty>,
                               _no_storage_rollback>;
        _allocation_guard<needs_rollback> allocation(&new_storage, _growth_deleter{&al});
        const pointer new_begin = new_storage.data();
        const pointer new_position = new_begin + position;
        const pointer old_position = old_begin + position;
        const pointer old_suffix = old_position + removed;
        element_guard prefix(new_begin, &al);
        element_guard incoming(new_position, &al);
        construct(new_position, n, al);
        if constexpr (!can_relocate) {
            incoming.current() = new_position + n;
        }
        if constexpr (appending) {
            if constexpr (can_relocate) {
                wjr::uninitialized_relocate_restrict_using_allocator(old_begin, old_end, new_begin,
                                                                     al);
                _deallocate();
            } else {
                wjr::uninitialized_move_restrict_using_allocator(old_begin, old_end, new_begin, al);
                prefix.current() = new_begin + old_size;
                _destroy_and_deallocate();
            }
            _take_storage(new_storage);
        } else {
            element_guard suffix(new_position + n, &al);
            if constexpr (can_relocate) {
                wjr::uninitialized_relocate_restrict_using_allocator(old_begin, old_position,
                                                                     new_begin, al);
                wjr::uninitialized_relocate_restrict_using_allocator(old_suffix, old_end,
                                                                     new_position + n, al);
                if constexpr (replacing) {
                    destroy_using_allocator(old_position, old_suffix, al);
                }
                _deallocate();
            } else {
                /** @note A throwing allocator hook must not end old lifetimes one by one. */
                wjr::uninitialized_move_restrict_using_allocator(old_begin, old_position, new_begin,
                                                                 al);
                prefix.current() = new_position;
                wjr::uninitialized_move_restrict_using_allocator(old_suffix, old_end,
                                                                 new_position + n, al);
                suffix.current() = new_begin + new_size;
                _destroy_and_deallocate();
            }
            _take_storage(new_storage);
            suffix.release();
        }
        incoming.release();
        prefix.release();
        allocation.release();
    }

    /** @brief Transfer capacity without ending source lifetimes before construction succeeds. */
    WJR_INTRINSIC_INLINE WJR_CONSTEXPR20 void _reallocate_guarded(size_type new_capacity) {
        auto &al = _get_allocator();
        const auto old_size = size();
        _grow_storage_type new_storage;
        uninitialized_construct(new_storage, old_size, new_capacity);
        _allocation_guard<true> allocation(&new_storage, _growth_deleter{&al});
        _uninitialized_rollback<pointer, _Alty> elements(new_storage.data(), &al);
        wjr::uninitialized_move_n_restrict_using_allocator(data(), old_size, new_storage.data(),
                                                           al);
        elements.current() = new_storage.data() + old_size;
        _destroy_and_deallocate();
        _take_storage(new_storage);
        elements.release();
        allocation.release();
    }

    template <typename Iter>
    WJR_CONSTEXPR20 void _range_append(Iter first, Iter last, std::input_iterator_tag) {
        for (; first != last; ++first) {
            emplace_back(*first);
        }
    }

    template <typename Iter>
    WJR_CONSTEXPR20 void _range_append(Iter first, Iter last, std::forward_iterator_tag) {
        if (WJR_UNLIKELY(first == last)) {
            return;
        }

        auto &al = _get_allocator();
        const pointer _begin = data();
        const pointer _end = end_unsafe();
        const pointer _buf_end = buf_end_unsafe();

        const auto n = static_cast<size_type>(std::distance(first, last));
        const auto _rest = static_cast<size_type>(_buf_end - _end);

        if (WJR_LIKELY(_rest >= n)) {
            wjr::uninitialized_copy_n_restrict_using_allocator(first, n, _end, al);
            _get_size() += n;
        } else {
            if constexpr (is_reallocatable::value) {
                const auto old_size = static_cast<size_type>(_end - _begin);
                const size_type new_capacity = get_growth_capacity(capacity(), old_size + n);

                constexpr bool pointer_iterator = [] {
                    if constexpr (std::is_pointer_v<Iter>) {
                        return true;
                    } else if constexpr (requires(Iter iter) { iter.base(); }) {
                        using base_type = remove_cvref_t<decltype(std::declval<Iter &>().base())>;
                        return std::is_pointer_v<base_type> &&
                               std::is_same_v<Iter, std::move_iterator<base_type>>;
                    } else {
                        return false;
                    }
                }();
                constexpr bool nothrow_incoming =
                    pointer_iterator &&
                    std::is_nothrow_constructible_v<value_type, iterator_reference_t<Iter>> &&
                    is_trivially_allocator_construct_v<_Alty, value_type,
                                                       iterator_reference_t<Iter>> &&
                    is_trivially_allocator_destroy_v<_Alty, value_type>;
                _grow<_append_growth, nothrow_incoming>(
                    n, new_capacity,
                    [first, last](pointer destination, size_type, _Alty &allocator) {
                        wjr::uninitialized_copy_restrict_using_allocator(first, last, destination,
                                                                         allocator);
                    });
            } else {
                _unreallocatable_unreachable(size() + n);
            }
        }
    }

    template <typename Iter>
    WJR_CONSTEXPR20 void _range_assign(Iter first, Iter last, std::input_iterator_tag) {
        pointer cur = data();
        const pointer _end = end_unsafe();

        for (; first != last && cur != _end; ++first, ++cur) {
            *cur = *first;
        }

        if (first == last) {
            _erase_at_end(cur);
        } else {
            _range_append(first, last, std::input_iterator_tag());
        }
    }

    template <typename Iter>
    WJR_CONSTEXPR20 void _range_assign(Iter first, Iter last, std::forward_iterator_tag) {
        const auto n = static_cast<size_type>(std::distance(first, last));
        auto &al = _get_allocator();
        const pointer _begin = data();
        const pointer _end = end_unsafe();

        if (n <= size()) {
            wjr::copy_restrict(first, last, _begin);
            _erase_at_end(_begin + n);
        } else if (WJR_LIKELY(n <= capacity())) {
            auto mid = first;
            std::advance(mid, size());
            wjr::copy_restrict(first, mid, data());
            wjr::uninitialized_copy_restrict_using_allocator(mid, last, _end, al);
            _get_size() = n;
        } else {
            if constexpr (is_reallocatable::value) {
                size_type new_capacity = get_growth_capacity(capacity(), n);

                _grow_storage_type new_storage;
                uninitialized_construct(new_storage, n, new_capacity);

                const pointer _new_begin = new_storage.data();
                if constexpr (std::is_pointer_v<Iter> &&
                              is_trivially_allocator_construct_v<_Alty, value_type,
                                                                 iterator_reference_t<Iter>> &&
                              is_trivially_allocator_destroy_v<_Alty, value_type> &&
                              std::is_nothrow_constructible_v<value_type,
                                                              iterator_reference_t<Iter>>) {
                    wjr::uninitialized_copy_n_restrict_using_allocator(first, n, _new_begin, al);
                } else {
                    const auto deallocate = [&al](_grow_storage_type *storage) {
                        storage->deallocate(al);
                    };
                    std::unique_ptr<_grow_storage_type, decltype(deallocate)> rollback(&new_storage,
                                                                                       deallocate);
                    wjr::uninitialized_copy_n_restrict_using_allocator(first, n, _new_begin, al);
                    rollback.release();
                }

                _destroy_and_deallocate();
                _take_storage(new_storage);
            } else {
                _unreallocatable_unreachable(n);
            }
        }
    }

    WJR_CONSTEXPR20 void _fill_assign(size_type n, const value_type &val) {
        auto &al = _get_allocator();

        if (WJR_UNLIKELY(n > capacity())) {
            if constexpr (is_reallocatable::value) {
                _grow_storage_type new_storage;
                uninitialized_construct(new_storage, n, n);

                if constexpr (std::is_nothrow_copy_constructible_v<value_type> &&
                              is_trivially_allocator_construct_v<_Alty, value_type,
                                                                 const value_type &> &&
                              is_trivially_allocator_destroy_v<_Alty, value_type>) {
                    wjr::uninitialized_fill_n_using_allocator(new_storage.data(), n, al, val);
                } else {
                    const auto deallocate = [&al](_grow_storage_type *storage) {
                        storage->deallocate(al);
                    };
                    std::unique_ptr<_grow_storage_type, decltype(deallocate)> rollback(&new_storage,
                                                                                       deallocate);
                    wjr::uninitialized_fill_n_using_allocator(new_storage.data(), n, al, val);
                    rollback.release();
                }

                _destroy_and_deallocate();
                _take_storage(new_storage);
                return;
            } else {
                _unreallocatable_unreachable(n);
            }
        }

        if (n > size()) {
            std::fill(begin_unsafe(), end_unsafe(), val);
            wjr::uninitialized_fill_n_using_allocator(end_unsafe(), n - size(), al, val);
            _get_size() = n;
        } else {
            _erase_at_end(std::fill_n(begin_unsafe(), n, val));
        }
    }

    template <typename... Args>
    WJR_CONSTEXPR20 void _realloc_insert(pointer pos, Args &&...args) {
        if constexpr (is_reallocatable::value) {
            auto &al = _get_allocator();
            const pointer old_begin = data();
            const pointer old_end = end_unsafe();
            const auto old_pos_size = static_cast<size_type>(pos - old_begin);
            const auto old_size = static_cast<size_type>(old_end - old_begin);
            const size_type new_size = old_size + 1;
            const size_type new_capacity = get_growth_capacity(old_size, new_size);

            constexpr bool nothrow_incoming =
                std::is_nothrow_constructible_v<value_type, Args &&...> &&
                is_trivially_allocator_construct_v<_Alty, value_type, Args &&...> &&
                is_trivially_allocator_destroy_v<_Alty, value_type>;
            constexpr bool nothrow_transfer =
                std::is_nothrow_move_constructible_v<value_type> &&
                is_trivially_allocator_construct_v<_Alty, value_type, value_type &&> &&
                std::is_nothrow_destructible_v<value_type> &&
                _is_nothrow_take_storage_impl<_grow_storage_type>;
            if constexpr (nothrow_incoming && nothrow_transfer) {
                _grow_storage_type new_storage;
                uninitialized_construct(new_storage, new_size, new_capacity);
                const pointer new_begin = new_storage.data();
                const pointer new_position = new_begin + old_pos_size;
                wjr::uninitialized_construct_using_allocator(new_position, al,
                                                             std::forward<Args>(args)...);
                wjr::uninitialized_move_n_restrict_using_allocator(old_begin, old_pos_size,
                                                                   new_begin, al);
                wjr::uninitialized_move_restrict_using_allocator(pos, old_end, new_position + 1,
                                                                 al);
                _destroy_and_deallocate();
                _take_storage(new_storage);
            } else {
                _grow<_insert_growth, nothrow_incoming>(
                    1, new_capacity,
                    [&](pointer destination, size_type, _Alty &allocator) {
                        wjr::uninitialized_construct_using_allocator(destination, allocator,
                                                                     std::forward<Args>(args)...);
                    },
                    old_pos_size);
            }
        } else {
            _unreallocatable_unreachable(size() + 1);
        }
    }

    template <typename... Args>
    WJR_CONSTEXPR20 void _realloc_insert_at_end(Args &&...args) {
        if constexpr (is_reallocatable::value) {
            auto &al = _get_allocator();
            const pointer old_begin = data();
            const pointer old_end = end_unsafe();
            const auto old_size = static_cast<size_type>(old_end - old_begin);
            const auto new_size = old_size + 1;
            const auto new_capacity = get_growth_capacity(old_size, new_size);
            constexpr bool nothrow_incoming =
                std::is_nothrow_constructible_v<value_type, Args &&...> &&
                is_trivially_allocator_construct_v<_Alty, value_type, Args &&...> &&
                is_trivially_allocator_destroy_v<_Alty, value_type>;
            constexpr bool nothrow_transfer =
                _is_nothrow_relocation && _is_nothrow_take_storage_impl<_grow_storage_type>;
            if constexpr (nothrow_incoming && nothrow_transfer) {
                _grow_storage_type new_storage;
                uninitialized_construct(new_storage, new_size, new_capacity);
                const pointer new_begin = new_storage.data();
                wjr::uninitialized_construct_using_allocator(new_begin + old_size, al,
                                                             std::forward<Args>(args)...);
                uninitialized_relocate_restrict_using_allocator(old_begin, old_end, new_begin, al);
                _deallocate();
                _take_storage(new_storage);
            } else {
                _grow<_append_growth, nothrow_incoming>(
                    1, new_capacity, [&](pointer destination, size_type, _Alty &allocator) {
                        wjr::uninitialized_construct_using_allocator(destination, allocator,
                                                                     std::forward<Args>(args)...);
                    });
            }
        } else {
            _unreallocatable_unreachable(size() + 1);
        }
    }

    WJR_CONSTEXPR20 void _fill_insert(pointer pos, size_type n, const value_type &val) {
        if (WJR_UNLIKELY(n == 0)) {
            return;
        }

        auto &al = _get_allocator();
        const pointer _begin = data();
        const pointer _end = end_unsafe();
        const pointer _buf_end = buf_end_unsafe();

        const auto _rest = static_cast<size_type>(_buf_end - _end);

        if (WJR_LIKELY(_rest >= n)) {
            const temporary_value_allocator tmp(al, val);
            const auto &real_val = *tmp.get();

            constexpr bool needs_rollback =
                !std::is_nothrow_move_assignable_v<value_type> ||
                !std::is_nothrow_copy_assignable_v<value_type> ||
                !std::is_nothrow_move_constructible_v<value_type> ||
                !is_trivially_allocator_construct_v<_Alty, value_type, value_type &&>;
            using tail_guard =
                std::conditional_t<needs_rollback, _uninitialized_rollback<pointer, _Alty>,
                                   _no_storage_rollback>;
            tail_guard rollback(_end, &al);

            const auto _elements_after = static_cast<size_type>(_end - pos);
            if (_elements_after > n) {
                wjr::uninitialized_move_n_restrict_using_allocator(_end - n, n, _end, al);
                if constexpr (needs_rollback)
                    rollback.current() = _end + n;
                std::move_backward(pos, _end - n, _end);
                std::fill_n(pos, n, real_val);
            } else {
                wjr::uninitialized_fill_n_using_allocator(_end, n - _elements_after, al, real_val);
                if constexpr (needs_rollback)
                    rollback.current() = pos + n;
                wjr::uninitialized_move_restrict_using_allocator(pos, _end, pos + n, al);
                if constexpr (needs_rollback)
                    rollback.current() = _end + n;
                std::fill(pos, _end, real_val);
            }

            _get_size() += n;
            rollback.release();
        } else {
            const auto old_size = static_cast<size_type>(_end - _begin);
            if constexpr (is_reallocatable::value) {
                const auto new_capacity = get_growth_capacity(capacity(), old_size + n);
                constexpr bool nothrow_incoming =
                    std::is_nothrow_copy_constructible_v<value_type> &&
                    is_trivially_allocator_construct_v<_Alty, value_type, const value_type &> &&
                    is_trivially_allocator_destroy_v<_Alty, value_type>;
                constexpr bool nothrow_transfer =
                    std::is_nothrow_move_constructible_v<value_type> &&
                    is_trivially_allocator_construct_v<_Alty, value_type, value_type &&> &&
                    std::is_nothrow_destructible_v<value_type> &&
                    _is_nothrow_take_storage_impl<_grow_storage_type>;
                if constexpr (nothrow_incoming && nothrow_transfer) {
                    _grow_storage_type new_storage;
                    uninitialized_construct(new_storage, old_size + n, new_capacity);
                    const pointer new_begin = new_storage.data();
                    const auto old_pos = static_cast<size_type>(pos - _begin);
                    wjr::uninitialized_fill_n_using_allocator(new_begin + old_pos, n, al, val);
                    wjr::uninitialized_move_restrict_using_allocator(_begin, pos, new_begin, al);
                    wjr::uninitialized_move_restrict_using_allocator(pos, _end,
                                                                     new_begin + old_pos + n, al);
                    _destroy_and_deallocate();
                    _take_storage(new_storage);
                } else {
                    _grow<_insert_growth, nothrow_incoming>(
                        n, new_capacity,
                        [&val](pointer destination, size_type count, _Alty &allocator) {
                            wjr::uninitialized_fill_n_using_allocator(destination, count, allocator,
                                                                      val);
                        },
                        static_cast<size_type>(pos - _begin));
                }
            } else {
                _unreallocatable_unreachable(old_size + n);
            }
        }
    }

    template <typename Ty>
    WJR_CONSTEXPR20 void _resize(const size_type new_size, const Ty &val) {
        const auto old_size = size();

        if constexpr (is_reallocatable::value) {
            if (new_size > old_size) {
                _append(new_size - old_size, val);
            } else if (new_size < old_size) {
                _erase_at_end(data() + new_size);
            }
        } else {
            auto &al = _get_allocator();

            const pointer _begin = data();
            const pointer _end = data() + old_size;

            if (WJR_UNLIKELY(new_size > capacity())) {
                _unreallocatable_unreachable(new_size);
            }

            if (new_size > old_size) {
                wjr::uninitialized_fill_n_using_allocator(_end, new_size - old_size, al, val);
            } else if (new_size < old_size) {
                destroy_using_allocator(_begin + new_size, _end, al);
            }

            _get_size() = new_size;
        }
    }

    template <typename Ty>
    WJR_CONSTEXPR20 void _append(size_type n, const Ty &val) {
        auto &al = _get_allocator();

        const auto old_size = size();
        const auto old_capacity = capacity();

        const pointer _begin = data();
        const pointer _end = _begin + old_size;

        const auto _rest = old_capacity - old_size;
        const auto new_size = old_size + n;

        if (WJR_LIKELY(_rest >= n)) {
            wjr::uninitialized_fill_n_using_allocator(_end, n, al, val);
            _get_size() = new_size;
        } else {
            if constexpr (is_reallocatable::value) {
                auto new_capacity = get_growth_capacity(old_capacity, new_size);

                constexpr bool nothrow_incoming = [] {
                    if constexpr (std::is_same_v<Ty, default_construct_t> ||
                                  std::is_same_v<Ty, value_construct_t>) {
                        return std::is_nothrow_default_constructible_v<value_type> &&
                               is_trivially_allocator_construct_v<_Alty, value_type> &&
                               is_trivially_allocator_destroy_v<_Alty, value_type>;
                    } else {
                        return std::is_nothrow_constructible_v<value_type, const Ty &> &&
                               is_trivially_allocator_construct_v<_Alty, value_type, const Ty &> &&
                               is_trivially_allocator_destroy_v<_Alty, value_type>;
                    }
                }();
                _grow<_append_growth, nothrow_incoming>(
                    n, new_capacity,
                    [&val](pointer destination, size_type count, _Alty &allocator) {
                        wjr::uninitialized_fill_n_using_allocator(destination, count, allocator,
                                                                  val);
                    });
            } else {
                _unreallocatable_unreachable(new_size);
            }
        }
    }

    template <typename Args>
    WJR_CONSTEXPR20 void _insert_aux(pointer pos, Args &&args) {
        auto &al = _get_allocator();
        const pointer _end = end_unsafe();

        wjr::uninitialized_construct_using_allocator(_end, al, std::move(*(_end - 1)));

        constexpr bool needs_rollback = !std::is_nothrow_move_assignable_v<value_type> ||
                                        !std::is_nothrow_assignable_v<value_type &, Args &&>;
        using element_guard =
            std::conditional_t<needs_rollback, _uninitialized_rollback<pointer, _Alty>,
                               _no_storage_rollback>;
        element_guard rollback(_end, &al);
        if constexpr (needs_rollback) {
            rollback.current() = _end + 1;
        }
        std::move_backward(pos, _end - 1, _end);
        *pos = std::forward<Args>(args);

        ++_get_size();
        rollback.release();
    }

    template <typename... Args>
    WJR_CONSTEXPR20 iterator _emplace_aux(pointer pos, Args &&...args) {
        auto &al = _get_allocator();
        const pointer _end = end_unsafe();
        const pointer _buf_end = buf_end_unsafe();

        if (WJR_LIKELY(_end != _buf_end)) {
            if (pos == _end) {
                wjr::uninitialized_construct_using_allocator(_end, al, std::forward<Args>(args)...);
                ++_get_size();
            } else {
                temporary_value_allocator tmp(al, std::forward<Args>(args)...);
                _insert_aux(pos, std::move(*tmp.get()));
            }

            return _make_iterator(pos);
        }

        const auto offset = static_cast<size_type>(pos - data());
        _realloc_insert(pos, std::forward<Args>(args)...);
        return begin() + offset;
    }

    template <typename Iter>
    WJR_CONSTEXPR20 void _replace_range_n(pointer old_first, pointer old_last,
                                          _insertion_cursor<Iter> first, size_type count) {
        const auto removed = static_cast<size_type>(old_last - old_first);
        const auto common = std::min(removed, count);
        if (common != 0)
            _assign_range_n(first, common, old_first);
        if (count < removed) {
            const auto tail_size = static_cast<size_type>(end_unsafe() - old_last);
            std::move(old_last, end_unsafe(), old_first + count);
            _erase_at_end(old_first + count + tail_size);
        } else if (count > removed) {
            _range_insert_n<Iter>(old_last, first, count - removed);
        }
    }

    template <typename Iter>
    WJR_CONSTEXPR20 void _range_replace(pointer old_first, pointer old_last, Iter new_begin,
                                        Iter new_last, std::input_iterator_tag) {
        for (; old_first != old_last && new_begin != new_last; ++old_first, ++new_begin) {
            *old_first = *new_begin;
        }

        if (new_begin == new_last) {
            _erase(old_first, old_last);
        } else {
            _range_insert(old_last, new_begin, new_last, std::input_iterator_tag());
        }
    }

    template <typename Iter>
    WJR_CONSTEXPR20 void _range_replace(pointer old_first, pointer old_last, Iter new_begin,
                                        Iter new_last, std::forward_iterator_tag) {
        const auto n = static_cast<size_type>(old_last - old_first);
        const auto m = static_cast<size_type>(std::distance(new_begin, new_last));

        if (m <= n) {
            _erase(std::copy_n(new_begin, m, old_first), old_last);
        } else {
            const auto _delta = m - n;

            auto &al = _get_allocator();
            const auto _begin = data();
            const auto _end = end_unsafe();
            const auto _buf_end = buf_end_unsafe();

            const auto _rest = static_cast<size_type>(_buf_end - _end);

            if (WJR_LIKELY(_rest >= _delta)) {
                constexpr bool needs_rollback =
                    !std::is_pointer_v<Iter> ||
                    !std::is_nothrow_assignable_v<value_type &, iterator_reference_t<Iter>> ||
                    !std::is_nothrow_move_assignable_v<value_type> ||
                    !std::is_nothrow_move_constructible_v<value_type> ||
                    !is_trivially_allocator_construct_v<_Alty, value_type, value_type &&>;
                using tail_guard =
                    std::conditional_t<needs_rollback, _uninitialized_rollback<pointer, _Alty>,
                                       _no_storage_rollback>;
                tail_guard rollback(_end, &al);

                const auto _elements_after = static_cast<size_type>(_end - old_first);
                if (_elements_after > m) {
                    wjr::uninitialized_move_using_allocator(_end - _delta, _end, _end, al);
                    if constexpr (needs_rollback)
                        rollback.current() = _end + _delta;
                    std::move_backward(old_last, _end - _delta, _end);
                    std::copy(new_begin, new_last, old_first);
                } else {
                    auto mid = new_begin;
                    std::advance(mid, _elements_after);
                    wjr::uninitialized_copy_using_allocator(mid, new_last, _end, al);
                    if constexpr (needs_rollback)
                        rollback.current() = old_first + m;
                    wjr::uninitialized_move_using_allocator(old_last, _end, old_first + m, al);
                    if constexpr (needs_rollback)
                        rollback.current() = _end + _delta;
                    std::copy(new_begin, mid, old_first);
                }
                _get_size() += _delta;
                rollback.release();
            } else {
                if constexpr (is_reallocatable::value) {
                    const auto old_size = static_cast<size_type>(_end - _begin);
                    const auto old_pos = static_cast<size_type>(old_first - _begin);
                    const auto new_capacity = get_growth_capacity(capacity(), old_size + _delta);
                    constexpr bool nothrow_incoming =
                        noexcept(_construct_range_n(new_begin, m, std::declval<pointer>()));
                    constexpr bool nothrow_transfer =
                        std::is_nothrow_move_constructible_v<value_type> &&
                        is_trivially_allocator_construct_v<_Alty, value_type, value_type &&> &&
                        is_trivially_allocator_destroy_v<_Alty, value_type> &&
                        std::is_nothrow_destructible_v<value_type> &&
                        _is_nothrow_take_storage_impl<_grow_storage_type>;
                    if constexpr (nothrow_incoming && nothrow_transfer) {
                        _grow_storage_type new_storage;
                        uninitialized_construct(new_storage, old_size + _delta, new_capacity);
                        const pointer output = new_storage.data();
                        wjr::uninitialized_copy_restrict_using_allocator(new_begin, new_last,
                                                                         output + old_pos, al);
                        wjr::uninitialized_move_restrict_using_allocator(_begin, old_first, output,
                                                                         al);
                        wjr::uninitialized_move_restrict_using_allocator(old_last, _end,
                                                                         output + old_pos + m, al);
                        _destroy_and_deallocate();
                        _take_storage(new_storage);
                    } else {
                        _grow<_replace_growth, nothrow_incoming>(
                            m, new_capacity,
                            [new_begin](pointer destination, size_type count, _Alty &allocator) {
                                wjr::uninitialized_copy_n_restrict_using_allocator(
                                    new_begin, count, destination, allocator);
                            },
                            old_pos, n);
                    }
                } else {
                    _unreallocatable_unreachable(size() + _delta);
                }
            }
        }
    }

    WJR_CONSTEXPR20 void _fill_replace(pointer old_first, pointer old_last, size_type m,
                                       const value_type &val) {
        const auto n = static_cast<size_type>(old_last - old_first);

        if (m <= n) {
            _erase(std::fill_n(old_first, m, val), old_last);
        } else {
            const auto _delta = m - n;

            auto &al = _get_allocator();
            const auto _begin = data();
            const auto _end = end_unsafe();
            const auto _buf_end = buf_end_unsafe();

            const auto _rest = static_cast<size_type>(_buf_end - _end);

            if (WJR_LIKELY(_rest >= _delta)) {
                const temporary_value_allocator tmp(al, val);
                const auto &real_value = *tmp.get();

                constexpr bool needs_rollback =
                    !std::is_nothrow_move_assignable_v<value_type> ||
                    !std::is_nothrow_copy_assignable_v<value_type> ||
                    !std::is_nothrow_move_constructible_v<value_type> ||
                    !is_trivially_allocator_construct_v<_Alty, value_type, value_type &&>;
                using tail_guard =
                    std::conditional_t<needs_rollback, _uninitialized_rollback<pointer, _Alty>,
                                       _no_storage_rollback>;
                tail_guard rollback(_end, &al);

                const auto _elements_after = static_cast<size_type>(_end - old_first);
                if (_elements_after > m) {
                    wjr::uninitialized_move_using_allocator(_end - _delta, _end, _end, al);
                    if constexpr (needs_rollback)
                        rollback.current() = _end + _delta;
                    std::move_backward(old_last, _end - _delta, _end);
                    std::fill_n(old_first, m, real_value);
                } else {
                    wjr::uninitialized_fill_n_using_allocator(_end, m - _elements_after, al,
                                                              real_value);
                    if constexpr (needs_rollback)
                        rollback.current() = old_first + m;
                    wjr::uninitialized_move_using_allocator(old_last, _end, old_first + m, al);
                    if constexpr (needs_rollback)
                        rollback.current() = _end + _delta;
                    std::fill(old_first, _end, real_value);
                }
                _get_size() += _delta;
                rollback.release();
            } else {
                if constexpr (is_reallocatable::value) {
                    const auto old_size = static_cast<size_type>(_end - _begin);
                    const auto old_pos = static_cast<size_type>(old_first - _begin);
                    const auto new_capacity = get_growth_capacity(capacity(), old_size + _delta);
                    constexpr bool nothrow_incoming =
                        std::is_nothrow_copy_constructible_v<value_type> &&
                        is_trivially_allocator_construct_v<_Alty, value_type, const value_type &> &&
                        is_trivially_allocator_destroy_v<_Alty, value_type>;
                    constexpr bool nothrow_transfer =
                        std::is_nothrow_move_constructible_v<value_type> &&
                        is_trivially_allocator_construct_v<_Alty, value_type, value_type &&> &&
                        std::is_nothrow_destructible_v<value_type> &&
                        _is_nothrow_take_storage_impl<_grow_storage_type>;
                    if constexpr (nothrow_incoming && nothrow_transfer) {
                        _grow_storage_type new_storage;
                        uninitialized_construct(new_storage, old_size + _delta, new_capacity);
                        const pointer output = new_storage.data();
                        wjr::uninitialized_fill_n_using_allocator(output + old_pos, m, al, val);
                        wjr::uninitialized_move_restrict_using_allocator(_begin, old_first, output,
                                                                         al);
                        wjr::uninitialized_move_restrict_using_allocator(old_last, _end,
                                                                         output + old_pos + m, al);
                        _destroy_and_deallocate();
                        _take_storage(new_storage);
                    } else {
                        _grow<_replace_growth, nothrow_incoming>(
                            m, new_capacity,
                            [&val](pointer destination, size_type count, _Alty &allocator) {
                                wjr::uninitialized_fill_n_using_allocator(destination, count,
                                                                          allocator, val);
                            },
                            old_pos, n);
                    }
                } else {
                    _unreallocatable_unreachable(size() + _delta);
                }
            }
        }
    }

    _pair_type m_pair;
};

template <legacy_iterator Iter, typename T = iterator_value_t<Iter>,
          typename Alloc = std::allocator<T>>
basic_vector(Iter, Iter, Alloc = Alloc()) -> basic_vector<default_vector_storage<T, Alloc>>;

template <typename S>
struct get_relocate_mode<basic_vector<S>> {
    static constexpr relocate_t value = basic_vector<S>::relocate_mode;
};

template <typename S>
requires std::is_standard_layout_v<basic_vector<S>>
struct container_of_fn<basic_vector<S>> {
    using base_type = basic_vector<S>;
    using value_type = S;

    base_type &operator()(value_type &ref) const noexcept {
        auto &_pair = container_of<typename base_type::_pair_type, std::in_place_index_t<1>>(ref);
        return *reinterpret_cast<base_type *>(reinterpret_cast<std::byte *>(std::addressof(_pair)) -
                                              offsetof(base_type, m_pair));
    }

    const base_type &operator()(const value_type &ref) const noexcept {
        const auto &_pair =
            container_of<typename base_type::_pair_type, std::in_place_index_t<1>>(ref);
        return *reinterpret_cast<const base_type *>(
            reinterpret_cast<const std::byte *>(std::addressof(_pair)) -
            offsetof(base_type, m_pair));
    }
};

template <typename S>
requires(!std::is_standard_layout_v<basic_vector<S>> && sizeof(basic_vector<S>) == sizeof(S))
struct container_of_fn<basic_vector<S>> {
    using base_type = basic_vector<S>;
    using value_type = S;

    base_type &operator()(value_type &ref) const noexcept {
        auto &_pair = container_of<typename base_type::_pair_type, value_type>(ref);
        return *reinterpret_cast<base_type *>(reinterpret_cast<std::byte *>(std::addressof(_pair)) -
                                              offsetof(base_type, m_pair));
    }

    const base_type &operator()(const value_type &ref) const noexcept {
        const auto &_pair = container_of<typename base_type::_pair_type, value_type>(ref);
        return *reinterpret_cast<const base_type *>(
            reinterpret_cast<const std::byte *>(std::addressof(_pair)) -
            offsetof(base_type, m_pair));
    }
};

template <typename T, typename Alloc = std::allocator<T>>
using vector = basic_vector<default_vector_storage<T, Alloc>>;

/**
 * @brief A vector with elements stored on the stack.
 *
 */
template <typename T, size_t Capacity>
using inplace_vector = basic_vector<inplace_vector_storage<T, Capacity>>;

/**
 * @brief
 *
 * @note Swap does not comply with the C++ specification/
 *
 */
template <typename T, size_t Capacity, typename Alloc = std::allocator<T>>
using small_vector = basic_vector<small_vector_storage<T, Capacity, Alloc>>;

/**
 * @brief A vector with fixed capacity by construction.
 *
 * @details Only allocate memory on construction and deallocation on
 * destruction. After construction, it cannot be expanded and can only be
 * modified through move assignment. For example, vector that using stack
 * allocator.
 */
template <typename T, typename Alloc = std::allocator<T>>
using fixed_vector = basic_vector<fixed_vector_storage<T, Alloc>>;

template <typename Storage>
void swap(basic_vector<Storage> &lhs,
          basic_vector<Storage> &rhs) noexcept(noexcept(lhs.swap(rhs))) {
    lhs.swap(rhs);
}

/**
 * @brief Remove matching elements in one stable compaction without allocating.
 * @return The number of removed elements; capacity is unchanged.
 * @note If comparison or assignment throws, values may change but all elements remain owned.
 */
template <typename Storage, typename U = typename basic_vector<Storage>::value_type>
requires(std::is_move_assignable_v<typename basic_vector<Storage>::value_type> &&
         requires(typename basic_vector<Storage>::reference element, const U &value) {
             static_cast<bool>(element == value);
         })
WJR_CONSTEXPR20 auto erase(basic_vector<Storage> &values, const U &value) ->
    typename basic_vector<Storage>::size_type {
    const auto original_size = values.size();
    values.erase(std::remove(values.begin(), values.end(), value), values.end());
    return original_size - values.size();
}

/**
 * @brief Remove elements satisfying predicate in one stable compaction without allocating.
 * @return The number of removed elements; capacity is unchanged.
 * @note If predicate or assignment throws, values may change but all elements remain owned.
 */
template <typename Storage, typename Predicate>
requires(std::is_move_assignable_v<typename basic_vector<Storage>::value_type> &&
         std::is_copy_constructible_v<Predicate> &&
         std::predicate<Predicate &, typename basic_vector<Storage>::reference>)
WJR_CONSTEXPR20 auto erase_if(basic_vector<Storage> &values, Predicate predicate) ->
    typename basic_vector<Storage>::size_type {
    const auto original_size = values.size();
    values.erase(std::remove_if(values.begin(), values.end(), std::move(predicate)), values.end());
    return original_size - values.size();
}

template <typename Storage>
bool operator==(const basic_vector<Storage> &lhs, const basic_vector<Storage> &rhs) {
    return std::equal(lhs.begin_unsafe(), lhs.end_unsafe(), rhs.begin_unsafe(), rhs.end_unsafe());
}

template <typename Storage>
bool operator!=(const basic_vector<Storage> &lhs, const basic_vector<Storage> &rhs) {
    return !(lhs == rhs);
}

template <typename Storage>
bool operator<(const basic_vector<Storage> &lhs, const basic_vector<Storage> &rhs) {
    return std::lexicographical_compare(lhs.begin_unsafe(), lhs.end_unsafe(), rhs.begin_unsafe(),
                                        rhs.end_unsafe());
}

template <typename Storage>
bool operator>(const basic_vector<Storage> &lhs, const basic_vector<Storage> &rhs) {
    return rhs < lhs;
}

template <typename Storage>
bool operator<=(const basic_vector<Storage> &lhs, const basic_vector<Storage> &rhs) {
    return !(rhs < lhs);
}

template <typename Storage>
bool operator>=(const basic_vector<Storage> &lhs, const basic_vector<Storage> &rhs) {
    return !(lhs < rhs);
}

} // namespace wjr

namespace std {

template <typename Storage>
constexpr void swap(wjr::basic_vector<Storage> &lhs,
                    wjr::basic_vector<Storage> &rhs) noexcept(noexcept(lhs.swap(rhs))) {
    lhs.swap(rhs);
}

} // namespace std

#endif // WJR_CONTAINER_VECTOR_HPP__