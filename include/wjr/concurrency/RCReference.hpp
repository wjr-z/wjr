#ifndef WJR_CONTAINER_INTRUSIVE_PTR_HPP__
#define WJR_CONTAINER_INTRUSIVE_PTR_HPP__

#include <wjr/type_traits.hpp>

#include <utility>

namespace wjr {

/// Owns an intrusive reference. T::drop_ref() must be noexcept.
/// T::add_ref() may throw before acquiring a reference.
template <typename T>
class RCReference {
    static constexpr bool is_noexcept_acquire() noexcept {
        return noexcept(std::declval<T *>()->add_ref());
    }

public:
    using element_type = T;
    using pointer = T *;

    RCReference() = default;
    RCReference(const RCReference &other) noexcept(is_noexcept_acquire()) {
        reset(other.m_handle, /*add_ref=*/true);
    }
    RCReference(RCReference &&other) noexcept { *this = std::move(other); }

    RCReference(T *h, bool add_ref) noexcept(is_noexcept_acquire()) { reset(h, add_ref); }

    RCReference &operator=(const RCReference &o) noexcept(is_noexcept_acquire()) {
        reset(o.m_handle, /*add_ref=*/true);
        return *this;
    }

    RCReference &operator=(RCReference &&o) noexcept {
        if (m_handle != o.m_handle) {
            auto *incoming = o.detach();
            drop(m_handle);
            m_handle = incoming;
        }
        return *this;
    }

    ~RCReference() noexcept { drop(m_handle); }

    void reset(T *h, bool add_ref) noexcept(is_noexcept_acquire()) {
        if (h != m_handle) {
            if (add_ref && h) {
                h->add_ref();
            }
            drop(m_handle);
            m_handle = h;
        }
    }

    T *operator->() const { return m_handle; }
    T &operator*() const { return *m_handle; }
    explicit operator bool() const noexcept { return get(); }
    T *get() const { return m_handle; }
    T *detach() noexcept {
        T *handle = m_handle;
        m_handle = nullptr;
        return handle;
    }

private:
    static void drop(T *h) noexcept {
        static_assert(noexcept(std::declval<T *>()->drop_ref()),
                      "RCReference requires noexcept drop_ref()");
        if (h) {
            h->drop_ref();
        }
    }

    pointer m_handle = nullptr;
};

template <typename T>
bool operator==(const RCReference<T> &lhs, const RCReference<T> &rhs) noexcept {
    return lhs.get() == rhs.get();
}

template <typename T>
bool operator!=(const RCReference<T> &lhs, const RCReference<T> &rhs) noexcept {
    return !(lhs == rhs);
}

} // namespace wjr

#endif // WJR_CONTAINER_INTRUSIVE_PTR_HPP__