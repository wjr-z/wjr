/**
 * @file charconv.hpp
 * @brief High-performance character conversion utilities
 * @author wjr
 *
 * Provides optimized functions for converting between integers and strings.
 * Similar to C++17 <charconv> but with additional optimizations and features.
 */

#ifndef WJR_FORMAT_CHARCONV_HPP__
#define WJR_FORMAT_CHARCONV_HPP__

#include <array>

#include <wjr/assert.hpp>
#include <wjr/concept/integral.hpp>
#include <wjr/container/type_traits.hpp>
#include <wjr/crtp/trivially_allocator_base.hpp>
#include <wjr/format/charconv-impl.hpp>
#include <wjr/math/bit.hpp>
#include <wjr/math/broadcast.hpp>
#include <wjr/math/count_digits.hpp>
#include <wjr/math/mul.hpp>
#include <wjr/memory/copy.hpp>
#include <wjr/string.hpp>

#if defined(WJR_ARCH_X86)
    #include <wjr/arch/x86/format/charconv.hpp>
#endif

namespace wjr {

static_assert(sizeof(char) == sizeof(uint8_t), "Not support currently.");

/// @private Internal implementation details for character conversion
namespace charconv_detail {

WJR_CONST constexpr bool isspace(uint8_t ch) noexcept { return isSpace(ch); }

/// @brief A complete byte-sized object type eligible for the contiguous conversion paths.
template <typename T>
concept fast_convert_value = std::is_object_v<T> && requires { sizeof(T); } && (sizeof(T) == 1) &&
                             std::is_trivially_copyable_v<T>;

/// @brief A contiguous iterator whose elements can be accessed as bytes.
template <typename Iter>
concept fast_convert_iterator =
    is_contiguous_iterator_v<Iter> && fast_convert_value<iterator_contiguous_value_t<Iter>>;

template <typename Iter>
inline constexpr bool _is_fast_convert_iterator_v = fast_convert_iterator<Iter>;

template <typename Value, typename Converter>
struct _is_valid_converter : std::false_type {};

template <typename Value>
struct _is_valid_converter<Value, char_converter_t> : is_nonbool_integral<Value> {};

template <typename Value>
struct _is_valid_converter<Value, origin_converter_t> : is_nonbool_unsigned_integral<Value> {};

template <typename Value, typename Converter>
inline constexpr bool _is_valid_converter_v = _is_valid_converter<Value, Converter>::value;

/// @brief Preserve the converter/value pairing, including origin converter's unsigned domain.
template <typename Converter, typename Value>
concept integer_converter = _is_valid_converter_v<Value, Converter>;

/// @brief Existing front/back/positional inserter iterator family.
template <typename Iter>
concept insert_iterator = is_any_insert_iterator_v<Iter>;

WJR_REGISTER_HAS_TYPE(to_chars_fast_fn_fast_conv,
                      MyBase::_fast_conv(std::declval<void *>(), std::declval<Args>()...), MyBase);

WJR_REGISTER_HAS_TYPE(from_chars_fast_fn_fast_conv,
                      MyBase::_fast_conv(std::declval<const void *>(), std::declval<Args>()...),
                      MyBase);

template <typename Iter>
struct output_value {
    using type = iterator_value_t<Iter>;
};

template <insert_iterator Iter>
struct output_value<Iter> {
    using type = typename Iter::container_type::value_type;
};

/// @brief Store digits as chars when the output iterator has no suitable byte value type.
template <typename Iter>
using fast_buffer_t = std::conditional_t<fast_convert_value<typename output_value<Iter>::type>,
                                         typename output_value<Iter>::type, char>;

template <typename Container>
struct _fast_container_inserter_test {
private:
    using traits_type = container_traits<Container>;

public:
    static constexpr int value =
        traits_type::is_trivially_contiguous_v && has_container_resize_v<Container, size_t>
            ? (has_container_resize_v<Container, size_t, default_construct_t> ? 2 : 1)
            : 0;

    static_assert(value != 2 || has_container_append_v<Container, size_t, default_construct_t>);
};

template <typename Iter, typename = void>
struct _is_fast_container_inserter {
    static constexpr int value = 0;
};

template <typename Iter>
requires is_back_insert_iterator_v<Iter> &&
         requires { _fast_container_inserter_test<typename Iter::container_type>::value; }
struct _is_fast_container_inserter<Iter> {
private:
    using container_type = typename Iter::container_type;

public:
    static constexpr int value =
        fast_convert_value<typename container_type::value_type> &&
                is_trivially_allocator_construct_v<typename container_type::allocator_type,
                                                   typename container_type::value_type,
                                                   charconv_detail::fast_buffer_t<Iter>>
            ? _fast_container_inserter_test<container_type>::value
            : 0;
};

template <typename Iter>
inline constexpr int is_fast_container_inserter_v = _is_fast_container_inserter<Iter>::value;

} // namespace charconv_detail

/// @private Precomputed conversion table for fast digit to character conversion
/// @details Requires operator() of Converter to be constexpr
template <typename Converter, uint32_t Base, int Unroll>
class _char_converter_table_t {
    static constexpr uint32_t pw2 = Unroll == 2 ? Base * Base : Base * Base * Base * Base;
    static_assert(pw2 <= 1024);

public:
    constexpr _char_converter_table_t() : table() {
        for (uint32_t i = 0, j = 0; i < pw2; ++i, j += Unroll) {
            uint32_t x = i;
            for (int k = Unroll - 1; ~k; --k) {
                table[j + k] = Converter::to(x % Base);
                x /= Base;
            }
        }
    }

    WJR_CONST constexpr char operator[](unsigned int idx) const noexcept { return table[idx]; }

    WJR_CONST constexpr const char *data() const noexcept { return table.data(); }

private:
    std::array<char, pw2 * Unroll> table;
};

/// @private Global instance of conversion table
template <typename Converter, uint32_t Base, int Unroll>
inline constexpr _char_converter_table_t<Converter, Base, Unroll> _char_converter_table{};

/// @private Base class for 2-digit unroll conversion optimization
template <uint64_t Base>
class _to_chars_unroll_2_fast_fn_impl_base {
public:
    template <typename Converter>
    WJR_INTRINSIC_INLINE static void _fast_conv(void *ptr, uint32_t val, Converter) noexcept {
        auto *const str = static_cast<char *>(ptr);
        if constexpr (Base * Base <= 16) {
            constexpr auto &table = _char_converter_table<Converter, Base, 4>;
            builtin_memcpy(str, table.data() + val * 4 + 2, 2);
        } else {
            constexpr auto &table = _char_converter_table<Converter, Base, 2>;
            builtin_memcpy(str, table.data() + val * 2, 2);
        }
    }
};

/// @private Specialization dispatcher for 2-digit unroll
template <uint64_t Base>
class _to_chars_unroll_2_fast_fn_impl {};

/// @private
template <>
class _to_chars_unroll_2_fast_fn_impl<2> : public _to_chars_unroll_2_fast_fn_impl_base<2> {};

/// @private
template <>
class _to_chars_unroll_2_fast_fn_impl<8> : public _to_chars_unroll_2_fast_fn_impl_base<8> {};

/// @private
template <>
class _to_chars_unroll_2_fast_fn_impl<10> : public _to_chars_unroll_2_fast_fn_impl_base<10> {};

/// @private
template <>
class _to_chars_unroll_2_fast_fn_impl<16> : public _to_chars_unroll_2_fast_fn_impl_base<16> {};

/// @private Base class for 4-digit unroll conversion optimization
template <uint64_t Base>
class _to_chars_unroll_4_fast_fn_impl_base {
public:
    template <typename Converter>
    WJR_INTRINSIC_INLINE static void _fast_conv(void *ptr, uint32_t val, Converter) noexcept {
        auto *const str = static_cast<char *>(ptr);
        if constexpr (Base * Base <= 16) {
            constexpr auto &table = _char_converter_table<Converter, Base, 4>;
            builtin_memcpy(str, table.data() + val * 4, 4);
        } else {
            constexpr auto &table = _char_converter_table<Converter, Base, 2>;
            constexpr auto Base2 = Base * Base;
            const uint32_t hi = val / Base2;
            const uint32_t lo = val % Base2;

            builtin_memcpy(str, table.data() + hi * 2, 2);
            builtin_memcpy(str + 2, table.data() + lo * 2, 2);
        }
    }
};

/// @private Specialization dispatcher for 4-digit unroll
template <uint64_t Base>
class _to_chars_unroll_4_fast_fn_impl {};

/// @private
template <>
class _to_chars_unroll_4_fast_fn_impl<2> : public _to_chars_unroll_4_fast_fn_impl_base<2> {};

/// @private
template <>
class _to_chars_unroll_4_fast_fn_impl<8> : public _to_chars_unroll_4_fast_fn_impl_base<8> {};

/// @private
template <>
class _to_chars_unroll_4_fast_fn_impl<10> : public _to_chars_unroll_4_fast_fn_impl_base<10> {};

/// @private
template <>
class _to_chars_unroll_4_fast_fn_impl<16> : public _to_chars_unroll_4_fast_fn_impl_base<16> {};

/// @private Base class for 8-digit unroll conversion optimization (decimal only)
template <uint64_t Base>
class _to_chars_unroll_8_fast_fn_impl_base {
    static_assert(Base == 10);

public:
#if WJR_HAS_BUILTIN(TO_CHARS_UNROLL_8_FAST)
    template <typename Converter>
    WJR_INTRINSIC_INLINE static void _fast_conv(void *ptr, uint32_t val, Converter conv) noexcept {
        builtin_to_chars_unroll_8_fast<Base>(ptr, val, conv);
    }
#endif
};

/// @private Specialization dispatcher for 8-digit unroll
template <uint64_t Base>
class _to_chars_unroll_8_fast_fn_impl {};

/// @private
template <>
class _to_chars_unroll_8_fast_fn_impl<10> : public _to_chars_unroll_8_fast_fn_impl_base<10> {};

/// @private Base class for 16-digit unroll conversion optimization
template <uint64_t Base>
class _to_chars_unroll_16_fast_fn_impl_base {
public:
#if WJR_HAS_BUILTIN(TO_CHARS_UNROLL_16_FAST)
    template <typename Converter>
    WJR_INTRINSIC_INLINE static void _fast_conv(void *ptr, uint64_t val, Converter conv) noexcept {
        builtin_to_chars_unroll_16_fast<Base>(ptr, val, conv);
    }
#endif
};

/// @private Specialization dispatcher for 16-digit unroll
template <uint64_t Base>
class _to_chars_unroll_16_fast_fn_impl {};

/// @private
template <>
class _to_chars_unroll_16_fast_fn_impl<10> : public _to_chars_unroll_16_fast_fn_impl_base<10> {};

/// @private Functor for 2-digit unroll conversion
template <uint64_t Base>
class _to_chars_unroll_2_fn : public _to_chars_unroll_2_fast_fn_impl<Base> {
    using Mybase = _to_chars_unroll_2_fast_fn_impl<Base>;

public:
    template <typename Converter>
    WJR_INTRINSIC_INLINE void operator()(uint8_t *ptr, uint32_t val,
                                         Converter conv) const noexcept {
        if constexpr (charconv_detail::has_to_chars_fast_fn_fast_conv_v<Mybase, uint32_t,
                                                                        Converter>) {
            Mybase::_fast_conv(ptr, val, conv);
        } else {
            ptr[0] = conv.template to<Base>(val / Base);
            ptr[1] = conv.template to<Base>(val % Base);
        }
    }
};

template <uint64_t Base>
inline constexpr _to_chars_unroll_2_fn<Base> _to_chars_unroll_2{};

/// @private Functor for 4-digit unroll conversion
template <uint64_t Base>
class _to_chars_unroll_4_fn_impl : public _to_chars_unroll_4_fast_fn_impl<Base> {
    using Mybase = _to_chars_unroll_4_fast_fn_impl<Base>;

public:
    template <typename Converter>
    WJR_INTRINSIC_INLINE void operator()(uint8_t *ptr, uint32_t val,
                                         Converter conv) const noexcept {
        if constexpr (charconv_detail::has_to_chars_fast_fn_fast_conv_v<Mybase, uint32_t,
                                                                        Converter>) {
            Mybase::_fast_conv(ptr, val, conv);
        } else {
            constexpr auto Base2 = Base * Base;
            _to_chars_unroll_2<Base>(ptr, val / Base2, conv);
            _to_chars_unroll_2<Base>(ptr + 2, val % Base2, conv);
        }
    }
};

template <uint64_t Base>
inline constexpr _to_chars_unroll_4_fn_impl<Base> _to_chars_unroll_4{};

/// @private Functor for 8-digit unroll conversion
template <uint64_t Base>
class _to_chars_unroll_8_fn_impl : public _to_chars_unroll_8_fast_fn_impl<Base> {
    using Mybase = _to_chars_unroll_8_fast_fn_impl<Base>;

public:
    template <typename Converter>
    WJR_INTRINSIC_INLINE void operator()(uint8_t *ptr, uint32_t val,
                                         Converter conv) const noexcept {
        if constexpr (charconv_detail::has_to_chars_fast_fn_fast_conv_v<Mybase, uint32_t,
                                                                        Converter>) {
            Mybase::_fast_conv(ptr, val, conv);
        } else {
            constexpr auto Base4 = Base * Base * Base * Base;
            _to_chars_unroll_4<Base>(ptr, val / Base4, conv);
            _to_chars_unroll_4<Base>(ptr + 4, val % Base4, conv);
        }
    }
};

template <uint64_t Base>
inline constexpr _to_chars_unroll_8_fn_impl<Base> _to_chars_unroll_8{};

/// @private Functor for 16-digit unroll conversion
template <uint64_t Base>
class _to_chars_unroll_16_fn_impl : public _to_chars_unroll_16_fast_fn_impl<Base> {
    using Mybase = _to_chars_unroll_16_fast_fn_impl<Base>;

public:
    template <typename Converter>
    WJR_INTRINSIC_INLINE void operator()(uint8_t *ptr, uint64_t val,
                                         Converter conv) const noexcept {
        if constexpr (charconv_detail::has_to_chars_fast_fn_fast_conv_v<Mybase, uint64_t,
                                                                        Converter>) {
            Mybase::_fast_conv(ptr, val, conv);
        } else {
            constexpr auto Base8 = Base * Base * Base * Base * Base * Base * Base * Base;
            _to_chars_unroll_8<Base>(ptr, val / Base8, conv);
            _to_chars_unroll_8<Base>(ptr + 8, val % Base8, conv);
        }
    }
};

template <uint64_t Base>
inline constexpr _to_chars_unroll_16_fn_impl<Base> _to_chars_unroll_16{};

/// @private Base class for 4-digit from_chars fast conversion
template <uint64_t Base>
class _from_chars_unroll_4_fast_fn_impl_base {
protected:
    WJR_CONST WJR_INTRINSIC_INLINE static uint32_t _fast_conv(uint32_t val) noexcept {
        return digits_literal_detail::_fast_conv_4<Base>(val);
    }

public:
    WJR_PURE WJR_INTRINSIC_INLINE static uint32_t _fast_conv(const void *ptr,
                                                             char_converter_t) noexcept {
        return _fast_conv(read_memory<uint32_t>(ptr) - 0x30303030u);
    }

    WJR_PURE WJR_INTRINSIC_INLINE static uint32_t _fast_conv(const void *ptr,
                                                             origin_converter_t) noexcept {
        return _fast_conv(read_memory<uint32_t>(ptr));
    }
};

/// @private Base class for 8-digit from_chars fast conversion
template <uint64_t Base>
class _from_chars_unroll_8_fast_fn_impl_base {
protected:
    WJR_CONST WJR_INTRINSIC_INLINE static uint32_t _fast_conv(uint64_t val) noexcept {
        return digits_literal_detail::_fast_conv_8<Base>(val);
    }

public:
    WJR_PURE WJR_INTRINSIC_INLINE static uint32_t
    _fast_conv(const void *ptr, WJR_MAYBE_UNUSED char_converter_t conv) noexcept {
#if WJR_HAS_BUILTIN(FROM_CHARS_UNROLL_8_FAST)
        return builtin_from_chars_unroll_8_fast<Base>(ptr, conv);
#else
        return _fast_conv(read_memory<uint64_t>(ptr) - 0x3030303030303030ull);
#endif
    }

    WJR_PURE WJR_INTRINSIC_INLINE static uint32_t
    _fast_conv(const void *ptr, WJR_MAYBE_UNUSED origin_converter_t conv) noexcept {
#if WJR_HAS_BUILTIN(FROM_CHARS_UNROLL_8_FAST)
        return builtin_from_chars_unroll_8_fast<Base>(ptr, conv);
#else
        return _fast_conv(read_memory<uint64_t>(ptr));
#endif
    }
};

template <uint64_t Base>
class _from_chars_unroll_16_fast_fn_impl_base {
#if WJR_HAS_BUILTIN(FROM_CHARS_UNROLL_16_FAST)
public:
    template <typename Converter>
    WJR_PURE WJR_INTRINSIC_INLINE static uint64_t _fast_conv(const void *ptr,
                                                             Converter conv) noexcept {
        return builtin_from_chars_unroll_16_fast<Base>(ptr, conv);
    }
#endif
};

template <uint64_t Base>
class _from_chars_unroll_4_fast_fn_impl {};

template <>
class _from_chars_unroll_4_fast_fn_impl<2> : public _from_chars_unroll_4_fast_fn_impl_base<2> {};

template <>
class _from_chars_unroll_4_fast_fn_impl<8> : public _from_chars_unroll_4_fast_fn_impl_base<8> {};

template <>
class _from_chars_unroll_4_fast_fn_impl<10> : public _from_chars_unroll_4_fast_fn_impl_base<10> {};

template <uint64_t Base>
class _from_chars_unroll_8_fast_fn_impl {};

/// @private
template <>
class _from_chars_unroll_8_fast_fn_impl<2> : public _from_chars_unroll_8_fast_fn_impl_base<2> {};

/// @private
template <>
class _from_chars_unroll_8_fast_fn_impl<8> : public _from_chars_unroll_8_fast_fn_impl_base<8> {};

/// @private
template <>
class _from_chars_unroll_8_fast_fn_impl<10> : public _from_chars_unroll_8_fast_fn_impl_base<10> {};

template <uint64_t Base>
class _from_chars_unroll_16_fast_fn_impl {};

/// @private`
template <>
class _from_chars_unroll_16_fast_fn_impl<2> : public _from_chars_unroll_16_fast_fn_impl_base<2> {};

/// @private
template <>
class _from_chars_unroll_16_fast_fn_impl<8> : public _from_chars_unroll_16_fast_fn_impl_base<8> {};

/// @private
template <>
class _from_chars_unroll_16_fast_fn_impl<10> : public _from_chars_unroll_16_fast_fn_impl_base<10> {
};

/// @private
template <uint64_t Base>
class _from_chars_unroll_4_fn : public _from_chars_unroll_4_fast_fn_impl<Base> {
    using Mybase = _from_chars_unroll_4_fast_fn_impl<Base>;

public:
    template <typename Converter>
    WJR_PURE WJR_INTRINSIC_INLINE uint64_t operator()(const uint8_t *ptr,
                                                      Converter conv) const noexcept {
        if constexpr (charconv_detail::has_from_chars_fast_fn_fast_conv_v<Mybase, Converter>) {
            return Mybase::_fast_conv(ptr, conv);
        } else {
            uint64_t value = 0;
            value = conv.template from<Base>(*ptr++);
            value = value * Base + conv.template from<Base>(*ptr++);
            value = value * Base + conv.template from<Base>(*ptr++);
            return value * Base + conv.template from<Base>(*ptr++);
        }
    }
};

template <uint64_t Base>
inline constexpr _from_chars_unroll_4_fn<Base> _from_chars_unroll_4{};

template <uint64_t Base>
class _from_chars_unroll_8_fn : public _from_chars_unroll_8_fast_fn_impl<Base> {
    using Mybase = _from_chars_unroll_8_fast_fn_impl<Base>;

public:
    template <typename Converter>
    WJR_PURE WJR_INTRINSIC_INLINE uint64_t operator()(const uint8_t *ptr,
                                                      Converter conv) const noexcept {
        if constexpr (charconv_detail::has_from_chars_fast_fn_fast_conv_v<Mybase, Converter>) {
            return Mybase::_fast_conv(ptr, conv);
        } else {
            constexpr uint64_t Base4 = Base * Base * Base * Base;
            return _from_chars_unroll_4<Base>(ptr, conv) * Base4 +
                   _from_chars_unroll_4<Base>(ptr + 4, conv);
        }
    }
};

template <uint64_t Base>
inline constexpr _from_chars_unroll_8_fn<Base> _from_chars_unroll_8{};

template <uint64_t Base>
class _from_chars_unroll_16_fn : public _from_chars_unroll_16_fast_fn_impl<Base> {
    using Mybase = _from_chars_unroll_16_fast_fn_impl<Base>;

public:
    template <typename Converter>
    WJR_PURE WJR_INTRINSIC_INLINE uint64_t operator()(const uint8_t *ptr,
                                                      Converter conv) const noexcept {
        if constexpr (charconv_detail::has_from_chars_fast_fn_fast_conv_v<Mybase, Converter>) {
            return Mybase::_fast_conv(ptr, conv);
        } else {
            constexpr uint64_t Base4 = Base * Base * Base * Base;
            constexpr uint64_t Base8 = Base4 * Base4;
            return _from_chars_unroll_8<Base>(ptr, conv) * Base8 +
                   _from_chars_unroll_8<Base>(ptr + 8, conv);
        }
    }
};

template <uint64_t Base>
inline constexpr _from_chars_unroll_16_fn<Base> _from_chars_unroll_16{};

/// @private Functor for backward (right-to-left) unsigned to_chars conversion
/// @details Base encoding:
/// - 0: dynamic base
/// - 1: base is power of two
/// - Other: specific base value
template <uint64_t Base>
class _unsigned_to_chars_backward_unchecked_fn {};

/// @private Global instance for backward conversion
template <uint64_t Base>
inline constexpr _unsigned_to_chars_backward_unchecked_fn<Base>
    _unsigned_to_chars_backward_unchecked{};

/// @private
template <>
class _unsigned_to_chars_backward_unchecked_fn<2> {
public:
    template <typename UnsignedValue, typename Converter>
    WJR_INTRINSIC_INLINE uint8_t *operator()(uint8_t *ptr, int n, UnsignedValue x,
                                             Converter conv) const noexcept {
        constexpr auto nd = std::numeric_limits<UnsignedValue>::digits;
        WJR_ASSERT_L2(x != 0);
        WJR_ASSERT_ASSUME(1 <= n && n <= nd);

        if (WJR_LIKELY(n >= 4)) {
            do {
                _to_chars_unroll_4<2>(ptr - 4, x & 0x0f, conv);
                ptr -= 4;
                x >>= 4;
                n -= 4;
            } while (WJR_LIKELY(n >= 4));

            if (WJR_UNLIKELY(n == 0)) {
                return ptr;
            }
        }

        switch (n) {
        case 3: {
            *--ptr = conv.template to<2>(x & 1);
            x >>= 1;
            WJR_FALLTHROUGH;
        }
        case 2: {
            _to_chars_unroll_2<2>(ptr - 2, static_cast<uint32_t>(x), conv);
            ptr -= 2;
            break;
        }
        case 1: {
            *--ptr = conv.template to<2>(x);
            break;
        }
        default: {
            WJR_UNREACHABLE();
            break;
        }
        }

        return ptr;
    }
};

/// @private
template <>
class _unsigned_to_chars_backward_unchecked_fn<8> {
public:
    template <typename UnsignedValue, typename Converter>
    WJR_INTRINSIC_INLINE uint8_t *operator()(uint8_t *ptr, int n, UnsignedValue x,
                                             Converter conv) const noexcept {
        constexpr auto nd = std::numeric_limits<UnsignedValue>::digits;
        WJR_ASSERT_L2(x != 0);
        WJR_ASSERT_ASSUME(1 <= n && n <= (nd + 2) / 3);

        if constexpr (nd >= 16) {
            if (WJR_LIKELY(n >= 4)) {
                do {
                    _to_chars_unroll_4<8>(ptr - 4, x & 0x0fff, conv);
                    ptr -= 4;
                    x >>= 12;
                    n -= 4;
                } while (WJR_LIKELY(n >= 4));

                if (WJR_UNLIKELY(n == 0)) {
                    return ptr;
                }
            }
        }

        switch (n) {
        case 3: {
            *--ptr = conv.template to<8>(x & 0x07);
            x >>= 3;
            WJR_FALLTHROUGH;
        }
        case 2: {
            _to_chars_unroll_2<8>(ptr - 2, x, conv);
            ptr -= 2;
            break;
        }
        case 1: {
            *--ptr = conv.template to<8>(x);
            break;
        }
        default: {
            WJR_UNREACHABLE();
            break;
        }
        }

        return ptr;
    }
};

/// @private
template <>
class _unsigned_to_chars_backward_unchecked_fn<16> {
public:
    template <typename UnsignedValue, typename Converter>
    WJR_INTRINSIC_INLINE uint8_t *operator()(uint8_t *ptr, int n, UnsignedValue x,
                                             Converter conv) const noexcept {
        constexpr auto nd = std::numeric_limits<UnsignedValue>::digits;
        WJR_ASSERT_L2(x != 0);
        WJR_ASSERT_ASSUME(1 <= n && n <= (nd + 3) / 4);

        if constexpr (nd >= 16) {
            if (WJR_LIKELY(n >= 4)) {
                do {
                    _to_chars_unroll_4<16>(ptr - 4, x & 0xffff, conv);
                    ptr -= 4;
                    x >>= 16;
                    n -= 4;
                } while (WJR_LIKELY(n >= 4));

                if (WJR_UNLIKELY(n == 0)) {
                    return ptr;
                }
            }
        }

        switch (n) {
        case 3: {
            *--ptr = conv.to(x & 0x0f);
            x >>= 4;
            WJR_FALLTHROUGH;
        }
        case 2: {
            _to_chars_unroll_2<16>(ptr - 2, x, conv);
            ptr -= 2;
            break;
        }
        case 1: {
            *--ptr = conv.to(x);
            break;
        }
        default: {
            WJR_UNREACHABLE();
            break;
        }
        }

        return ptr;
    }
};

template <>
class _unsigned_to_chars_backward_unchecked_fn<1> {
public:
    template <typename UnsignedValue, typename Converter>
    WJR_INTRINSIC_INLINE uint8_t *operator()(uint8_t *ptr, int n, UnsignedValue x, int bits,
                                             Converter conv) const noexcept {
        WJR_ASSERT_L2(x != 0);
        WJR_ASSERT_ASSUME(1 <= n && n <= std::numeric_limits<UnsignedValue>::digits);

        const unsigned int mask = (1U << bits) - 1;

        do {
            *--ptr = conv.to(x & mask);
            x >>= bits;
            --n;
        } while (WJR_LIKELY(n != 0));

        return ptr;
    }
};

/// @private
template <>
class _unsigned_to_chars_backward_unchecked_fn<10> {
public:
    template <typename UnsignedValue, typename Converter>
    WJR_INTRINSIC_INLINE uint8_t *operator()(uint8_t *ptr, UnsignedValue val,
                                             Converter conv) const noexcept {
        WJR_ASSERT_ASSUME(val != 0);

        if (WJR_LIKELY(val >= 100)) {
            do {
                _to_chars_unroll_2<10>(ptr - 2, val % 100, conv);
                ptr -= 2;
                val /= 100;
            } while (WJR_LIKELY(val >= 100));
        }

        // todo : The branch prediction rate here is 50%, maybe a branchless algorithm is
        // better.
        if (val < 10) {
            *--ptr = conv.template to<10>(val);
            return ptr;
        }

        _to_chars_unroll_2<10>(ptr - 2, static_cast<uint32_t>(val), conv);
        ptr -= 2;
        return ptr;
    }
};

template <typename Value, typename IBase, typename Converter>
uint8_t *_fast_to_chars_backward_unchecked_impl(uint8_t *ptr, Value val, IBase ibase,
                                                Converter conv) noexcept {
    if (WJR_UNLIKELY(val == 0)) {
        *--ptr = conv.template to<1>(0);
        return ptr;
    }

    auto uVal = to_unsigned(val);
    int sign = 0;

    if constexpr (std::is_signed_v<Value>) {
        if (val < 0) {
            sign = 1;
            uVal = static_cast<decltype(uVal)>(0 - uVal);
        }
    }

    const unsigned int base = ibase;

    switch (base) {
    case 2: {
        ptr = _unsigned_to_chars_backward_unchecked<2>(ptr, count_digits<2>(uVal), uVal, conv);
        break;
    }
    case 8: {
        ptr = _unsigned_to_chars_backward_unchecked<8>(ptr, count_digits<8>(uVal), uVal, conv);
        break;
    }
    case 16: {
        ptr = _unsigned_to_chars_backward_unchecked<16>(ptr, count_digits<16>(uVal), uVal, conv);
        break;
    }
    case 4:
    case 32: {
        const int bits = base == 4 ? 2 : 5;
        ptr = _unsigned_to_chars_backward_unchecked<1>(ptr, count_digits<1>(uVal, bits), uVal, bits,
                                                       conv);
        break;
    }
    case 10: {
        ptr = _unsigned_to_chars_backward_unchecked<10>(ptr, uVal, conv);
        break;
    }
    default: {
        WJR_UNREACHABLE();
        break;
    }
    }

    if constexpr (std::is_signed_v<Value>) {
        if (sign) {
            *--ptr = '-';
        }
    }

    return ptr;
}

template <typename Iter, typename Value, typename IBase, typename Converter>
Iter _to_chars_backward_unchecked_impl(Iter first, Value val, IBase ibase,
                                       Converter conv) noexcept {
    const auto _ptr = reinterpret_cast<uint8_t *>(wjr::to_address(first));
    const auto _end = _fast_to_chars_backward_unchecked_impl(_ptr, val, ibase, conv);
    return first + std::distance(_ptr, _end);
}

/**
 * @brief Convert an unsigned integer to a string in reverse order without
 * checking buf size.
 *
 * @details Only use fast_convert mode.
 *
 */
template <charconv_detail::fast_convert_iterator Iter, typename Value, unsigned int IBase = 10,
          charconv_detail::integer_converter<Value> Converter = char_converter_t>
Iter to_chars_backward_unchecked(Iter first, Value val,
                                 integral_constant<unsigned int, IBase> ic = {},
                                 Converter conv = {}) noexcept {
    return _to_chars_backward_unchecked_impl(first, val, ic, conv);
}

template <typename Iter, typename Value, typename Converter>
Iter to_chars_backward_unchecked_dynamic(Iter first, Value val, unsigned int base,
                                         Converter conv) noexcept {
    if WJR_BUILTIN_CONSTANT_CONSTEXPR (WJR_BUILTIN_CONSTANT_P(base)) {
        switch (base) {
        case 2: {
            return to_chars_backward_unchecked(first, val, 2_u, conv);
        }
        case 8: {
            return to_chars_backward_unchecked(first, val, 8_u, conv);
        }
        case 16: {
            return to_chars_backward_unchecked(first, val, 16_u, conv);
        }
        case 10: {
            return to_chars_backward_unchecked(first, val, 10_u, conv);
        }
        default: {
            break;
        }
        }
    }

    return _to_chars_backward_unchecked_impl(first, val, base, conv);
}

/**
 * @brief Convert an unsigned integer to a string in reverse order without
 * checking buf size.
 *
 *
 */
template <charconv_detail::fast_convert_iterator Iter, typename Value, nonbool_integral IBase,
          charconv_detail::integer_converter<Value> Converter = char_converter_t>
Iter to_chars_backward_unchecked(Iter first, Value val, IBase base, Converter conv = {}) noexcept {
    return to_chars_backward_unchecked_dynamic(first, val, static_cast<unsigned int>(base), conv);
}

/// @private Fast to_chars implementation for contiguous bytes
template <typename Value, typename IBase, typename Converter>
to_chars_result<uint8_t *> _fast_to_chars_impl(uint8_t *first, uint8_t *last, Value val,
                                               IBase ibase, Converter conv) noexcept {
    if (WJR_UNLIKELY(val == 0)) {
        if (WJR_UNLIKELY(first == last)) {
            return {last, std::errc::value_too_large};
        }

        *first++ = conv.template to<1>(0);
        return {first, std::errc{}};
    }

    auto uVal = to_unsigned(val);

    if constexpr (std::is_signed_v<Value>) {
        if (val < 0) {
            if (WJR_UNLIKELY(first == last)) {
                return {last, std::errc::value_too_large};
            }

            *first++ = '-';
            uVal = static_cast<decltype(uVal)>(0 - uVal);
        }
    }

    const unsigned int base = ibase;
    const auto size = std::distance(first, last);

    switch (base) {
    case 2: {
        const int n = count_digits<2>(uVal);
        if (WJR_LIKELY(n <= size)) {
            first += n;
            (void)_unsigned_to_chars_backward_unchecked<2>(first, n, uVal, conv);
            return {first, std::errc{}};
        }

        break;
    }
    case 8: {
        const int n = count_digits<8>(uVal);
        if (WJR_LIKELY(n <= size)) {
            first += n;
            (void)_unsigned_to_chars_backward_unchecked<8>(first, n, uVal, conv);
            return {first, std::errc{}};
        }

        break;
    }
    case 16: {
        const int n = count_digits<16>(uVal);
        if (WJR_LIKELY(n <= size)) {
            first += n;
            (void)_unsigned_to_chars_backward_unchecked<16>(first, n, uVal, conv);
            return {first, std::errc{}};
        }

        break;
    }
    case 4:
    case 32: {
        const int bits = base == 4 ? 2 : 5;
        const int n = count_digits<1>(uVal, bits);
        if (WJR_LIKELY(n <= size)) {
            first += n;
            (void)_unsigned_to_chars_backward_unchecked<1>(first, n, uVal, bits, conv);
            return {first, std::errc{}};
        }

        break;
    }
    case 10: {
        const int n = count_digits<10>(uVal);
        if (WJR_LIKELY(n <= size)) {
            first += n;
            (void)_unsigned_to_chars_backward_unchecked<10>(first, uVal, conv);
            return {first, std::errc{}};
        }

        break;
    }
    default: {
        WJR_UNREACHABLE();
        break;
    }
    }

    return {last, std::errc::value_too_large};
}

namespace charconv_detail {

/// @private Select the digit writer, its maximum output length and any precomputed count.
template <typename Value, typename Base, typename Visit>
WJR_INTRINSIC_INLINE decltype(auto)
dispatch_magnitude(Base input_base, std::make_unsigned_t<Value> magnitude, Visit visit) {
    constexpr auto binary_digits = std::numeric_limits<decltype(magnitude)>::digits;
    constexpr auto decimal_digits = std::numeric_limits<Value>::digits10 + 1;
    const unsigned int base = input_base;
    switch (base) {
    case 2:
        return visit.template operator()<2, binary_digits>(count_digits<2>(magnitude), 0);
    case 8:
        return visit.template operator()<8, (binary_digits + 2) / 3>(count_digits<8>(magnitude), 0);
    case 16:
        return visit.template operator()<16, (binary_digits + 3) / 4>(count_digits<16>(magnitude),
                                                                      0);
    case 4:
    case 32: {
        const int bits = base == 4 ? 2 : 5;
        return visit.template operator()<1, (binary_digits + 1) / 2>(
            count_digits<1>(magnitude, bits), bits);
    }
    case 10:
        return visit.template operator()<10, decimal_digits>(0, 0);
    default:
        WJR_UNREACHABLE();
    }
}

template <unsigned int Base, typename Byte, typename Unsigned, typename Converter>
WJR_INTRINSIC_INLINE Byte *write_magnitude(Byte *end, Unsigned value, int digits, int bits,
                                           Converter conv) noexcept {
    auto *out = reinterpret_cast<uint8_t *>(end);
    if constexpr (Base == 10) {
        return reinterpret_cast<Byte *>(
            _unsigned_to_chars_backward_unchecked<10>(out, value, conv));
    } else if constexpr (Base == 1) {
        return reinterpret_cast<Byte *>(
            _unsigned_to_chars_backward_unchecked<1>(out, digits, value, bits, conv));
    } else {
        return reinterpret_cast<Byte *>(
            _unsigned_to_chars_backward_unchecked<Base>(out, digits, value, conv));
    }
}

template <unsigned int Base, bool Signed, typename Byte, typename Unsigned, typename Converter>
WJR_INTRINSIC_INLINE Byte *write_signed_magnitude(Byte *end, Unsigned value, int digits, int bits,
                                                  int sign, Converter conv) noexcept {
    auto *out = write_magnitude<Base>(end, value, digits, bits, conv);
    if constexpr (Signed) {
        if (sign) {
            *--out = '-';
        }
    }
    return out;
}

/// @private Write a magnitude to a bounded range.
template <typename Value, typename Iter, typename Converter>
struct checked_magnitude_output {
    Iter first;
    Iter last;
    std::make_unsigned_t<Value> magnitude;
    int sign;
    WJR_NO_UNIQUE_ADDRESS Converter conv;

    template <unsigned int Base, size_t Capacity>
    WJR_INTRINSIC_INLINE to_chars_result<Iter> operator()(int digits, int bits) {
        constexpr auto is_signed = std::is_signed_v<Value>;
        constexpr auto is_random_access = is_random_access_iterator_v<Iter>;
        if constexpr (is_random_access && Base != 10) {
            if (WJR_UNLIKELY(digits + sign > std::distance(first, last))) {
                return {last, std::errc::value_too_large};
            }
        }

        std::array<charconv_detail::fast_buffer_t<Iter>, Capacity + (is_signed && is_random_access)>
            buffer;
        auto *const end = buffer.data() + buffer.size();
        auto *out = charconv_detail::write_magnitude<Base>(end, magnitude, digits, bits, conv);
        if constexpr (is_random_access) {
            if constexpr (Base == 10) {
                if (WJR_UNLIKELY(end - out + sign > std::distance(first, last))) {
                    return {last, std::errc::value_too_large};
                }
            }
            if constexpr (is_signed) {
                if (sign) {
                    *--out = '-';
                }
            }
            return {wjr::copy(out, end, first), std::errc{}};
        } else {
            do {
                if (WJR_UNLIKELY(first == last)) {
                    return {last, std::errc::value_too_large};
                }
                *first++ = *out++;
            } while (out != end);
            return {first, std::errc{}};
        }
    }
};

/// @private Write a formatted magnitude to an insertion iterator or a scratch buffer.
template <typename Value, typename Iter, typename Converter>
struct unchecked_magnitude_output {
    Iter ptr;
    std::make_unsigned_t<Value> magnitude;
    int sign;
    WJR_NO_UNIQUE_ADDRESS Converter conv;

    template <unsigned int Base, size_t Capacity>
    WJR_INTRINSIC_INLINE Iter operator()(int digits, int bits) {
        constexpr auto is_signed = std::is_signed_v<Value>;
        constexpr auto inserter = charconv_detail::is_fast_container_inserter_v<Iter>;
        if constexpr (inserter != 0) {
            if constexpr (Base == 10) {
                digits = count_digits<10>(magnitude);
            }
            auto &cont = get_inserter_container(ptr);
            const auto size = cont.size() + digits + sign;
#if defined(__cpp_lib_string_resize_and_overwrite) &&                                              \
    __cpp_lib_string_resize_and_overwrite >= 202110L
            auto overwrite = [&](auto *data, size_t) noexcept {
                charconv_detail::write_signed_magnitude<Base, is_signed>(data + size, magnitude,
                                                                         digits, bits, sign, conv);
                return size;
            };
            if constexpr (requires { cont.resize_and_overwrite(size, overwrite); }) {
                cont.resize_and_overwrite(size, overwrite);
                return ptr;
            }
#endif
            if constexpr (inserter == 1) {
                resize(cont, size);
            } else {
                append(cont, digits + sign, default_construct);
            }
            charconv_detail::write_signed_magnitude<Base, is_signed>(
                cont.data() + cont.size(), magnitude, digits, bits, sign, conv);
            return ptr;
        } else {
            std::array<charconv_detail::fast_buffer_t<Iter>, Capacity + is_signed> buffer;
            auto *const end = buffer.data() + buffer.size();
            auto *out = charconv_detail::write_signed_magnitude<Base, is_signed>(
                end, magnitude, digits, bits, sign, conv);
            return wjr::copy(out, end, ptr);
        }
    }
};

} // namespace charconv_detail

/// @private Fallback to_chars implementation for non-contiguous iterators
template <typename Iter, typename Value, typename IBase, typename Converter>
to_chars_result<Iter> _fallback_to_chars_impl(Iter first, Iter last, Value val, IBase ibase,
                                              Converter conv) noexcept {
    constexpr auto is_signed = std::is_signed_v<Value>;
    constexpr auto is_random_access = is_random_access_iterator_v<Iter>;

    if (WJR_UNLIKELY(val == 0)) {
        if (WJR_UNLIKELY(first == last)) {
            return {last, std::errc::value_too_large};
        }

        *first++ = conv.template to<1>(0);
        return {first, std::errc{}};
    }

    auto uVal = to_unsigned(val);
    int sign = 0;

    if constexpr (is_signed) {
        if constexpr (is_random_access) {
            if (val < 0) {
                if (WJR_UNLIKELY(first == last)) {
                    return {last, std::errc::value_too_large};
                }

                sign = 1;
                uVal = static_cast<decltype(uVal)>(0 - uVal);
            }
        } else {
            if (val < 0) {
                if (WJR_UNLIKELY(first == last)) {
                    return {last, std::errc::value_too_large};
                }

                *first++ = '-';
                uVal = static_cast<decltype(uVal)>(0 - uVal);
            }
        }
    }

    return charconv_detail::dispatch_magnitude<Value>(
        ibase, uVal,
        charconv_detail::checked_magnitude_output<Value, Iter, Converter>{first, last, uVal, sign,
                                                                          conv});
}

/// @private Internal to_chars implementation dispatcher
template <typename Iter, typename Value, typename IBase, typename Converter>
to_chars_result<Iter> _to_chars_impl(Iter first, Iter last, Value val, IBase ibase,
                                     Converter conv) noexcept {
    if constexpr (charconv_detail::fast_convert_iterator<Iter>) {
        const auto _first = reinterpret_cast<uint8_t *>(wjr::to_address(first));
        const auto _last = reinterpret_cast<uint8_t *>(wjr::to_address(last));
        const auto _result = _fast_to_chars_impl(_first, _last, val, ibase, conv);
        return {first + std::distance(_first, _result.ptr), _result.ec};
    } else {
        return _fallback_to_chars_impl(first, last, val, ibase, conv);
    }
}

template <typename Value, typename IBase, typename Converter>
uint8_t *_fast_to_chars_unchecked_impl(uint8_t *ptr, Value val, IBase ibase,
                                       Converter conv) noexcept {
    if (WJR_UNLIKELY(val == 0)) {
        *ptr++ = conv.template to<1>(0);
        return ptr;
    }

    auto uVal = to_unsigned(val);

    if constexpr (std::is_signed_v<Value>) {
        if (val < 0) {
            *ptr++ = '-';
            uVal = static_cast<decltype(uVal)>(0 - uVal);
        }
    }

    const unsigned int base = ibase;

    switch (base) {
    case 2: {
        const int n = count_digits<2>(uVal);
        ptr += n;
        (void)_unsigned_to_chars_backward_unchecked<2>(ptr, n, uVal, conv);
        return ptr;
    }
    case 8: {
        const int n = count_digits<8>(uVal);
        ptr += n;
        (void)_unsigned_to_chars_backward_unchecked<8>(ptr, n, uVal, conv);
        return ptr;
    }
    case 16: {
        const int n = count_digits<16>(uVal);
        ptr += n;
        (void)_unsigned_to_chars_backward_unchecked<16>(ptr, n, uVal, conv);
        return ptr;
    }
    case 4:
    case 32: {
        const int bits = base == 4 ? 2 : 5;
        const int n = count_digits<1>(uVal, bits);
        ptr += n;
        (void)_unsigned_to_chars_backward_unchecked<1>(ptr, n, uVal, bits, conv);
        return ptr;
    }
    case 10: {
        const int n = count_digits<10>(uVal);
        ptr += n;
        (void)_unsigned_to_chars_backward_unchecked<10>(ptr, uVal, conv);
        return ptr;
    }
    default: {
        WJR_UNREACHABLE();
        break;
    }
    }
}

template <typename Iter, typename Value, typename IBase, typename Converter>
Iter _fallback_to_chars_unchecked_impl(Iter ptr, Value val, IBase ibase, Converter conv) noexcept {
    constexpr auto is_signed = std::is_signed_v<Value>;
    if (WJR_UNLIKELY(val == 0)) {
        *ptr++ = conv.template to<1>(0);
        return ptr;
    }

    auto uVal = to_unsigned(val);
    int sign = 0;

    if constexpr (is_signed) {
        if (val < 0) {
            sign = 1;
            uVal = static_cast<decltype(uVal)>(0 - uVal);
        }
    }

    return charconv_detail::dispatch_magnitude<Value>(
        ibase, uVal,
        charconv_detail::unchecked_magnitude_output<Value, Iter, Converter>{ptr, uVal, sign, conv});
}

/// @private Internal to_chars_unchecked implementation dispatcher
template <typename Iter, typename Value, typename IBase, typename Converter>
Iter _to_chars_unchecked_impl(Iter ptr, Value val, IBase ibase, Converter conv) noexcept {
    if constexpr (charconv_detail::fast_convert_iterator<Iter>) {
        const auto _ptr = reinterpret_cast<uint8_t *>(wjr::to_address(ptr));
        const auto _result = _fast_to_chars_unchecked_impl(_ptr, val, ibase, conv);
        return ptr + std::distance(_ptr, _result);
    } else {
        return _fallback_to_chars_unchecked_impl(ptr, val, ibase, conv);
    }
}
/**
 * @brief Convert unsigned integer to string with buffer size checking
 *
 * @tparam Iter Output iterator type
 * @tparam Value Unsigned integer type to convert
 * @tparam IBase Numeric base (compile-time constant), default 10
 * @tparam Converter Character converter type, default char_converter_t
 * @param ptr Iterator to start of output buffer
 * @param last Iterator to end of output buffer
 * @param val Value to convert
 * @param ic Base as integral_constant (default 10_u)
 * @param conv Converter instance
 * @return to_chars_result<Iter> Result with ptr past last written char, or {last,
 * errc::value_too_large} on overflow
 *
 * @details Converts integer to string representation in specified base.
 * Uses optimized paths for common bases (2, 8, 10, 16).
 */
template <typename Iter, typename Value, unsigned int IBase = 10,
          charconv_detail::integer_converter<Value> Converter = char_converter_t>
to_chars_result<Iter> to_chars(Iter ptr, Iter last, Value val,
                               integral_constant<unsigned int, IBase> ic = {},
                               Converter conv = {}) noexcept {
    return _to_chars_impl(ptr, last, val, ic, conv);
}

/// @private Runtime dispatch for to_chars with dynamic base
template <typename Iter, typename Value, typename Converter>
to_chars_result<Iter> to_chars_dynamic(Iter ptr, Iter last, Value val, unsigned int base,
                                       Converter conv) noexcept {
    if WJR_BUILTIN_CONSTANT_CONSTEXPR (WJR_BUILTIN_CONSTANT_P(base)) {
        switch (base) {
        case 2: {
            return to_chars(ptr, last, val, 2_u, conv);
        }
        case 8: {
            return to_chars(ptr, last, val, 8_u, conv);
        }
        case 16: {
            return to_chars(ptr, last, val, 16_u, conv);
        }
        case 10: {
            return to_chars(ptr, last, val, 10_u, conv);
        }
        default: {
            break;
        }
        }
    }

    return _to_chars_impl(ptr, last, val, base, conv);
}

/**
 * @brief Convert unsigned integer to string with runtime base
 *
 * @tparam Iter Output iterator type
 * @tparam Value Unsigned integer type to convert
 * @tparam IBase Integer type for base (runtime value)
 * @tparam Converter Character converter type, default char_converter_t
 * @param ptr Iterator to start of output buffer
 * @param last Iterator to end of output buffer
 * @param val Value to convert
 * @param base Numeric base (2-36, runtime value)
 * @param conv Converter instance
 * @return to_chars_result<Iter> Result with ptr past last written char, or {last,
 * errc::value_too_large} on overflow
 *
 * @details Runtime version of to_chars. Dispatches to optimized compile-time paths for common
 * bases.
 */
template <typename Iter, typename Value, nonbool_integral IBase,
          charconv_detail::integer_converter<Value> Converter = char_converter_t>
to_chars_result<Iter> to_chars(Iter ptr, Iter last, Value val, IBase base,
                               Converter conv = {}) noexcept {
    return to_chars_dynamic(ptr, last, val, static_cast<unsigned int>(base), conv);
}

/**
 * @brief Convert unsigned integer to string without buffer size checking
 *
 * @tparam Iter Output iterator type
 * @tparam Value Unsigned integer type to convert
 * @tparam IBase Numeric base (compile-time constant), default 10
 * @tparam Converter Character converter type, default char_converter_t
 * @param ptr Iterator to start of output buffer (must have sufficient space)
 * @param val Value to convert
 * @param ic Base as integral_constant (default 10_u)
 * @param conv Converter instance
 * @return Iter Iterator past last written character
 *
 * @details Assumes buffer has sufficient space. Uses fast paths:
 * - Fast mode: Direct pointer manipulation for contiguous iterators
 * - Fallback mode: Uses temporary buffer then copies result
 * @warning Undefined behavior if buffer is too small
 */
template <typename Iter, typename Value, unsigned int IBase = 10,
          charconv_detail::integer_converter<Value> Converter = char_converter_t>
Iter to_chars_unchecked(Iter ptr, Value val, integral_constant<unsigned int, IBase> ic = {},
                        Converter conv = {}) noexcept {
    return _to_chars_unchecked_impl(ptr, val, ic, conv);
}

/// @private Runtime dispatch for to_chars_unchecked with dynamic base
template <typename Iter, typename Value, typename Converter>
Iter to_chars_unchecked_dynamic(Iter ptr, Value val, unsigned int base, Converter conv) noexcept {
    if WJR_BUILTIN_CONSTANT_CONSTEXPR (WJR_BUILTIN_CONSTANT_P(base)) {
        switch (base) {
        case 2: {
            return to_chars_unchecked(ptr, val, 2_u, conv);
        }
        case 8: {
            return to_chars_unchecked(ptr, val, 8_u, conv);
        }
        case 16: {
            return to_chars_unchecked(ptr, val, 16_u, conv);
        }
        case 10: {
            return to_chars_unchecked(ptr, val, 10_u, conv);
        }
        default: {
            break;
        }
        }
    }

    return _to_chars_unchecked_impl(ptr, val, base, conv);
}

/**
 * @brief Convert unsigned integer to string without checking (runtime base)
 *
 * @tparam Iter Output iterator type
 * @tparam Value Unsigned integer type to convert
 * @tparam IBase Integer type for base (runtime value)
 * @tparam Converter Character converter type, default char_converter_t
 * @param ptr Iterator to start of output buffer (must have sufficient space)
 * @param val Value to convert
 * @param base Numeric base (2-36, runtime value)
 * @param conv Converter instance
 * @return Iter Iterator past last written character
 *
 * @details Runtime base version. Dispatches to optimized paths for common bases.
 * @warning Undefined behavior if buffer is too small
 */
template <typename Iter, typename Value, nonbool_integral IBase,
          charconv_detail::integer_converter<Value> Converter = char_converter_t>
Iter to_chars_unchecked(Iter ptr, Value val, IBase base, Converter conv = {}) noexcept {
    return to_chars_unchecked_dynamic(ptr, val, static_cast<unsigned int>(base), conv);
}

/// @private Functor for unchecked unsigned from_chars conversion
template <uint64_t Base>
class _unsigned_from_chars_unchecked_fn {};

template <uint64_t Base>
inline constexpr _unsigned_from_chars_unchecked_fn<Base> _unsigned_from_chars_unchecked{};

template <>
class _unsigned_from_chars_unchecked_fn<2> {
public:
    template <typename UnsignedValue, typename Converter>
    WJR_INTRINSIC_INLINE void operator()(const uint8_t *first, const uint8_t *last,
                                         UnsignedValue &val, Converter conv) const noexcept {
        constexpr auto nd = std::numeric_limits<UnsignedValue>::digits;

        auto n = std::distance(first, last);
        WJR_ASSERT_ASSUME(1 <= n && n <= nd);

        if constexpr (nd >= 16) {
            if (WJR_LIKELY(n >= 8)) {
                do {
                    val = (val << 8) + _from_chars_unroll_8<2>(first, conv);
                    first += 8;
                    n -= 8;
                } while (WJR_LIKELY(n >= 8));

                if (WJR_UNLIKELY(n == 0)) {
                    return;
                }
            }
        } else if constexpr (nd == 8) {
            if (WJR_LIKELY(n == 8)) {
                val = _from_chars_unroll_8<2>(first, conv);
                first += 8;
                return;
            }
        }

        switch (n) {
        case 7: {
            val = (val << 1) + conv.template from<2>(*first++);
            WJR_FALLTHROUGH;
        }
        case 6: {
            val = (val << 1) + conv.template from<2>(*first++);
            WJR_FALLTHROUGH;
        }
        case 5: {
            val = (val << 1) + conv.template from<2>(*first++);
            WJR_FALLTHROUGH;
        }
        case 4: {
            val <<= 4;
            val += _from_chars_unroll_4<2>(first, conv);
            first += 4;
            break;
        }
        case 3: {
            val = (val << 1) + conv.template from<2>(*first++);
            WJR_FALLTHROUGH;
        }
        case 2: {
            val = (val << 1) + conv.template from<2>(*first++);
            WJR_FALLTHROUGH;
        }
        case 1: {
            val = (val << 1) + conv.template from<2>(*first++);
            break;
        }
        default: {
            WJR_UNREACHABLE();
            break;
        }
        }
    }
};

template <>
class _unsigned_from_chars_unchecked_fn<8> {
public:
    template <typename UnsignedValue, typename Converter>
    WJR_INTRINSIC_INLINE void operator()(const uint8_t *first, const uint8_t *last,
                                         UnsignedValue &val, Converter conv) const noexcept {
        constexpr auto nd = std::numeric_limits<UnsignedValue>::digits;

        auto n = std::distance(first, last);
        WJR_ASSERT_ASSUME(1 <= n && n <= (nd + 2) / 3);

        if constexpr (nd >= 32) {
            if (WJR_LIKELY(n >= 8)) {
                do {
                    val = (val << 24) + _from_chars_unroll_8<8>(first, conv);
                    first += 8;
                    n -= 8;
                } while (WJR_LIKELY(n >= 8));

                if (WJR_UNLIKELY(n == 0)) {
                    return;
                }
            }
        }

        switch (n) {
        case 7: {
            val = (val << 3) + conv.template from<8>(*first++);
            WJR_FALLTHROUGH;
        }
        case 6: {
            val = (val << 3) + conv.template from<8>(*first++);
            WJR_FALLTHROUGH;
        }
        case 5: {
            val = (val << 3) + conv.template from<8>(*first++);
            WJR_FALLTHROUGH;
        }
        case 4: {
            val <<= 12;
            val += _from_chars_unroll_4<8>(first, conv);
            first += 4;
            break;
        }
        case 3: {
            val = (val << 3) + conv.template from<8>(*first++);
            WJR_FALLTHROUGH;
        }
        case 2: {
            val = (val << 3) + conv.template from<8>(*first++);
            WJR_FALLTHROUGH;
        }
        case 1: {
            val = (val << 3) + conv.template from<8>(*first++);
            break;
        }
        default: {
            WJR_UNREACHABLE();
            break;
        }
        }
    }
};

template <>
class _unsigned_from_chars_unchecked_fn<16> {
public:
    template <typename UnsignedValue, typename Converter>
    WJR_INTRINSIC_INLINE void operator()(const uint8_t *first, const uint8_t *last,
                                         UnsignedValue &val, Converter conv) const noexcept {
        constexpr auto nd = std::numeric_limits<UnsignedValue>::digits;

        auto n = std::distance(first, last);
        WJR_ASSERT_ASSUME(1 <= n && n <= (nd + 3) / 4);

        if constexpr (nd >= 64) {
            if (WJR_LIKELY(n >= 8)) {
                do {
                    val = (val << 32) + _from_chars_unroll_8<16>(first, conv);
                    first += 8;
                    n -= 8;
                } while (WJR_LIKELY(n >= 8));

                if (WJR_UNLIKELY(n == 0)) {
                    return;
                }
            }
        } else if constexpr (nd == 32) {
            if (WJR_UNLIKELY(n == 8)) {
                val = _from_chars_unroll_8<16>(first, conv);
                first += 8;
                return;
            }
        }

        switch (n) {
        case 7: {
            val = (val << 4) + conv.template from<16>(*first++);
            WJR_FALLTHROUGH;
        }
        case 6: {
            val = (val << 4) + conv.template from<16>(*first++);
            WJR_FALLTHROUGH;
        }
        case 5: {
            val = (val << 4) + conv.template from<16>(*first++);
            WJR_FALLTHROUGH;
        }
        case 4: {
            val <<= 16;
            val += _from_chars_unroll_4<16>(first, conv);
            first += 4;
            break;
        }
        case 3: {
            val = (val << 4) + conv.template from<16>(*first++);
            WJR_FALLTHROUGH;
        }
        case 2: {
            val = (val << 4) + conv.template from<16>(*first++);
            WJR_FALLTHROUGH;
        }
        case 1: {
            val = (val << 4) + conv.template from<16>(*first++);
            break;
        }
        default: {
            WJR_UNREACHABLE();
            break;
        }
        }
    }
};

template <>
class _unsigned_from_chars_unchecked_fn<1> {};

template <>
class _unsigned_from_chars_unchecked_fn<10> {
public:
    template <typename UnsignedValue, typename Converter>
    WJR_INTRINSIC_INLINE void operator()(const uint8_t *first, const uint8_t *last,
                                         UnsignedValue &val, Converter conv) const noexcept {
        constexpr auto nd = std::numeric_limits<UnsignedValue>::digits10 + 1;

        const auto n = std::distance(first, last);
        WJR_ASSUME(1 <= n && n <= nd);

        if constexpr (nd >= 8) {
            if (WJR_UNLIKELY(n >= 8)) {
                if constexpr (nd >= 16) {
                    if (WJR_UNLIKELY(n >= 16)) {
                        val = _from_chars_unroll_16<10>(first, conv);

                        if (n >= 19) {
                            val = val * 10 + conv.template from<10>(first[16]);
                            val = val * 10 + conv.template from<10>(first[17]);
                            val = val * 10 + conv.template from<10>(first[18]);

                            if (n == 19) {
                                return;
                            }

                            val = val * 10 + conv.template from<10>(first[19]);
                            return;
                        }

                        if (n == 16) {
                            return;
                        }

                        val = val * 10 + conv.template from<10>(first[16]);

                        if (n == 17) {
                            return;
                        }

                        val = val * 10 + conv.template from<10>(first[17]);
                        return;
                    }
                }

                val = _from_chars_unroll_8<10>(first, conv);

                if (WJR_UNLIKELY(n >= 12)) {
                    val = (val * 10000) + _from_chars_unroll_4<10>(first + 8, conv);

                    if (n == 12) {
                        return;
                    }

                    val = val * 10 + conv.template from<10>(first[12]);

                    if (n == 13) {
                        return;
                    }

                    val = val * 10 + conv.template from<10>(first[13]);

                    if (n == 14) {
                        return;
                    }

                    val = val * 10 + conv.template from<10>(first[14]);
                    return;
                }

                if (n == 8) {
                    return;
                }

                val = val * 10 + conv.template from<10>(first[8]);

                if (n == 9) {
                    return;
                }

                val = val * 10 + conv.template from<10>(first[9]);

                if (n == 10) {
                    return;
                }

                val = val * 10 + conv.template from<10>(first[10]);
                return;
            }
        }

        if (WJR_UNLIKELY(n >= 4)) {
            val = _from_chars_unroll_4<10>(first, conv);

            if (n == 4) {
                return;
            }

            val = val * 10 + conv.template from<10>(first[4]);

            if (n == 5) {
                return;
            }

            val = val * 10 + conv.template from<10>(first[5]);

            if (n == 6) {
                return;
            }

            val = val * 10 + conv.template from<10>(first[6]);
            return;
        }

        val = conv.template from<10>(first[0]);

        if (n == 1) {
            return;
        }

        val = val * 10 + conv.template from<10>(first[1]);

        if (n == 2) {
            return;
        }

        val = val * 10 + conv.template from<10>(first[2]);
    }
};

template <typename Value, typename IBase, typename Converter>
void _fast_from_chars_unchecked_impl(const uint8_t *first, const uint8_t *last, Value &val,
                                     IBase ibase, Converter conv) noexcept {
    int sign = 0;

    if constexpr (std::is_signed_v<Value>) {
        WJR_ASSERT(first != last);

        if (*first == '-') {
            ++first;
            sign = 1;
        }
    }

    std::make_unsigned_t<Value> uVal = 0;

    const unsigned int base = ibase;

    switch (base) {
    case 2: {
        _unsigned_from_chars_unchecked<2>(first, last, uVal, conv);
        break;
    }
    case 8: {
        _unsigned_from_chars_unchecked<8>(first, last, uVal, conv);
        break;
    }
    case 16: {
        _unsigned_from_chars_unchecked<16>(first, last, uVal, conv);
        break;
    }
    case 10: {
        _unsigned_from_chars_unchecked<10>(first, last, uVal, conv);
        break;
    }
    default: {
        WJR_UNREACHABLE();
        break;
    }
    }

    if (sign) {
        val = -static_cast<Value>(uVal);
    } else {
        val = static_cast<Value>(uVal);
    }
}

template <typename Iter, typename Value, typename IBase, typename Converter>
void _from_chars_unchecked_impl(Iter first, Iter last, Value &val, IBase ibase,
                                Converter conv) noexcept {
    const auto _first = reinterpret_cast<const uint8_t *>(wjr::to_address(first));
    const auto _last = reinterpret_cast<const uint8_t *>(wjr::to_address(last));
    _fast_from_chars_unchecked_impl(_first, _last, val, ibase, conv);
}

template <charconv_detail::fast_convert_iterator Iter, typename Value, unsigned int IBase = 10,
          charconv_detail::integer_converter<Value> Converter = char_converter_t>
void from_chars_unchecked(Iter first, Iter last, Value &val,
                          integral_constant<unsigned int, IBase> ic = {},
                          Converter conv = {}) noexcept {
    _from_chars_unchecked_impl(first, last, val, ic, conv);
}

template <typename Iter, typename Value, typename IBase, typename Converter>
void from_chars_unchecked_dynamic(Iter first, Iter last, Value &val, unsigned int base,
                                  Converter conv) noexcept {
    if WJR_BUILTIN_CONSTANT_CONSTEXPR (WJR_BUILTIN_CONSTANT_P(base)) {
        switch (base) {
        case 2: {
            _from_chars_unchecked_impl(first, last, val, 2_u, conv);
            return;
        }
        case 8: {
            _from_chars_unchecked_impl(first, last, val, 8_u, conv);
            return;
        }
        case 16: {
            _from_chars_unchecked_impl(first, last, val, 16_u, conv);
            return;
        }
        case 10: {
            _from_chars_unchecked_impl(first, last, val, 10_u, conv);
            return;
        }
        default: {
            break;
        }
        }
    }

    _from_chars_unchecked_impl(first, last, val, base, conv);
}

template <charconv_detail::fast_convert_iterator Iter, typename Value, nonbool_integral IBase,
          charconv_detail::integer_converter<Value> Converter = char_converter_t>
void from_chars_unchecked(Iter first, Iter last, Value &val, IBase base,
                          Converter conv = {}) noexcept {
    from_chars_unchecked_dynamic(first, last, val, static_cast<unsigned int>(base), conv);
}

namespace charconv_detail {

// The range ends or contains a non-digit within the first eight bytes.
// Unroll at most seven matching digits, which always fit this accumulator.
template <unsigned Base, typename UInt, typename Converter>
WJR_INTRINSIC_INLINE from_chars_result<const uint8_t *>
parse_short(const uint8_t *first, const uint8_t *last, UInt &value, Converter conv) noexcept {
    const auto digit = conv.template from<Base>(*first);
    if (digit >= Base)
        return {first, std::errc::invalid_argument};
    value = static_cast<UInt>(digit);
    ++first;
    WJR_UNROLL(6)
    for (unsigned i = 1; i < 7; ++i) {
        if (first == last)
            break;
        const auto next = conv.template from<Base>(*first);
        if (next >= Base)
            break;
        value = static_cast<UInt>(value * Base + next);
        ++first;
    }
    return {first, std::errc{}};
}

template <typename UInt, typename Converter>
WJR_INTRINSIC_INLINE from_chars_result<const uint8_t *>
parse_binary(const uint8_t *first, const uint8_t *last, UInt &value, Converter conv) noexcept {
    if (WJR_LIKELY(last - first < 8))
        return parse_short<2>(first, last, value, conv);
    constexpr auto zero = conv.template to<2>(0);
    const auto *const start = first;
    while (first != last && *first == zero)
        ++first;
    const auto *const significant = first;
    value = 0;
    while (last - first >= 8) {
        const uint64_t digits = read_memory<uint64_t>(first) - broadcast<uint8_t, uint64_t>(zero);
        if (digits & 0xfefefefefefefefeull)
            break;
        // Weights 128, 64, ..., 1 pack the eight binary digits into the
        // high byte. Partial sums are at most 255, so no carry can enter it.
        const auto bits = static_cast<uint8_t>((digits * 0x8040201008040201ull) >> 56);
        value = static_cast<UInt>((value << 8) | bits);
        first += 8;
    }
    while (first != last) {
        const auto digit = conv.template from<2>(*first);
        if (digit >= 2)
            break;
        value = static_cast<UInt>((value << 1) | digit);
        ++first;
    }
    if (first == start)
        return {first, std::errc::invalid_argument};
    if (first - significant > std::numeric_limits<UInt>::digits)
        return {first, std::errc::result_out_of_range};
    return {first, std::errc{}};
}

// The first invalid byte either has its high bit set, or sets it when adding
// 118. All preceding valid bytes are in [0, 9] and cannot carry or borrow.
template <typename Converter>
WJR_INTRINSIC_INLINE bool read_decimal_block(const uint8_t *first, uint32_t &value,
                                             Converter conv) noexcept {
    constexpr uint64_t zero = broadcast<uint8_t, uint64_t>(conv.template to<10>(0));
    const uint64_t digits = read_memory<uint64_t>(first) - zero;
    if ((digits | (digits + 0x7676767676767676ull)) & 0x8080808080808080ull)
        return false;
    // Two independent 32-bit reductions keep the 64-bit mask constants
    // out of the caller's short path.
    value = digits_literal_detail::_fast_conv_4<10>(static_cast<uint32_t>(digits)) * 10000 +
            digits_literal_detail::_fast_conv_4<10>(static_cast<uint32_t>(digits >> 32));
    return true;
}

// On overflow the destination stays untouched, but the whole digit sequence
// still belongs to this number. Share this path across destination widths.
template <unsigned Base, typename Converter>
WJR_COLD inline const uint8_t *skip_digits(const uint8_t *first, const uint8_t *last, unsigned base,
                                           Converter conv) noexcept {
    if constexpr (Base == 10) {
        uint32_t ignored;
        while (last - first >= 8 && read_decimal_block(first, ignored, conv))
            first += 8;
    }
    while (first != last && conv.template from<Base>(*first) < base)
        ++first;
    return first;
}

template <unsigned Base, typename UInt, typename Converter>
WJR_INTRINSIC_INLINE from_chars_result<const uint8_t *>
parse_digits(const uint8_t *first, const uint8_t *last, UInt &value, unsigned base,
             Converter conv) noexcept {
    if constexpr (Base == 10 && std::numeric_limits<UInt>::digits10 >= 8) {
        uint32_t block;
        if (WJR_LIKELY(last - first < 8) || !read_decimal_block(first, block, conv))
            return parse_short<10>(first, last, value, conv);
        first += 8;
        value = block;
        if constexpr (std::numeric_limits<UInt>::digits10 >= 16) {
            if (last - first >= 8 && read_decimal_block(first, block, conv)) {
                value = value * 100000000 + block;
                first += 8;
            }
        }
        // Only leading zero blocks can be skipped without changing the magnitude.
        if (WJR_UNLIKELY(last - first >= 8 && value == 0)) {
            constexpr auto zeros = broadcast<uint8_t, uint64_t>(conv.template to<10>(0));
            while (last - first >= 8 && read_memory<uint64_t>(first) == zeros)
                first += 8;
        }
    } else {
        const auto digit = conv.template from<Base>(*first);
        if (digit >= base)
            return {first, std::errc::invalid_argument};
        value = static_cast<UInt>(digit);
        ++first;
    }

    while (first != last) {
        const auto digit = conv.template from<Base>(*first);
        if (digit >= base)
            break;
        ++first;
        if (WJR_UNLIKELY(mul_overflow(value, base, value) || add_overflow(value, digit, value))) {
            return {skip_digits<Base>(first, last, base, conv), std::errc::result_out_of_range};
        }
    }
    return {first, std::errc{}};
}

} // namespace charconv_detail

/// @private Fast from_chars implementation for contiguous bytes
template <typename Value, typename IBase, typename Converter>
WJR_INTRINSIC_INLINE from_chars_result<const uint8_t *>
_fast_from_chars_impl(const uint8_t *first, const uint8_t *last, Value &val, IBase ibase,
                      Converter conv) noexcept {
    constexpr auto is_signed = std::is_signed_v<Value>;

    if (WJR_UNLIKELY(first == last)) {
        return {first, std::errc::invalid_argument};
    }

    // A single digit fits every destination. Handle it before sign,
    // accumulator setup and dispatch, including the dynamic-base case.
    if (last - first == 1 && ibase >= 2 && ibase <= 10) {
        const auto digit = conv.template from<10>(*first);
        if (digit >= static_cast<unsigned>(ibase))
            return {first, std::errc::invalid_argument};
        val = static_cast<Value>(digit);
        return {last, std::errc{}};
    }

    const auto *const start = first;
    const bool negative = is_signed && *first == '-';
    if (negative && ++first == last)
        return {start, std::errc::invalid_argument};

    // A word-sized accumulator also lets narrow outputs use the short parser.
    using UnsignedValue = std::make_unsigned_t<decltype(+val)>;
    UnsignedValue uVal;

    from_chars_result<const uint8_t *> ret;

    const unsigned int base = ibase;
    switch (base) {
    case 2: {
        ret = charconv_detail::parse_binary(first, last, uVal, conv);
        break;
    }
    case 10: {
        ret = charconv_detail::parse_digits<10>(first, last, uVal, 10, conv);
        break;
    }
    default: {
        if (base < 2 || base > 36)
            return {start, std::errc::invalid_argument};
        ret = charconv_detail::parse_digits<0>(first, last, uVal, base, conv);
        break;
    }
    }

    // Construct each result directly. Copying ret here can cause MSVC x64 to
    // reload the entire result from the stack after storing its two fields.
    if (WJR_UNLIKELY(!ret)) {
        if (negative && ret.ec == std::errc::invalid_argument)
            return {start, std::errc::invalid_argument};
        return {ret.ptr, ret.ec};
    }
    if constexpr (is_signed) {
        const auto limit = static_cast<UnsignedValue>(std::numeric_limits<Value>::max());
        if (uVal > limit + static_cast<UnsignedValue>(negative))
            return {ret.ptr, std::errc::result_out_of_range};
        // Negate the magnitude before converting to signed, including |min()|.
        val = static_cast<Value>(negative ? UnsignedValue(0) - uVal : uVal);
    } else {
        if constexpr (sizeof(Value) < sizeof(UnsignedValue)) {
            if (uVal > std::numeric_limits<Value>::max())
                return {ret.ptr, std::errc::result_out_of_range};
        }
        val = static_cast<Value>(uVal);
    }
    return {ret.ptr, std::errc{}};
}

/// @private Internal from_chars implementation dispatcher
template <typename Value, typename IBase, typename Converter>
WJR_INTRINSIC_INLINE from_chars_result<const char *>
_from_chars_impl(const char *first, const char *last, Value &val, IBase ibase,
                 Converter conv) noexcept {
    const auto _first = reinterpret_cast<const uint8_t *>(first);
    const auto _last = reinterpret_cast<const uint8_t *>(last);

    const auto ret = _fast_from_chars_impl(_first, _last, val, ibase, conv);

    return {reinterpret_cast<const char *>(ret.ptr), ret.ec};
}

/**
 * @brief Parse string to integer with compile-time base
 *
 * @tparam Value Integer type (signed or unsigned)
 * @tparam IBase Numeric base (compile-time constant), default 10
 * @tparam Converter Character converter type, default char_converter_t
 * @param first Pointer to start of string
 * @param last Pointer to end of string
 * @param val Reference to store parsed value
 * @param ic Base as integral_constant (default 10_u)
 * @param conv Converter instance
 * @return from_chars_result Result with ptr past last parsed char and error code
 *
 * @details Bases 2-36. Only signed values accept a leading minus. No whitespace or
 * radix prefix is skipped. On failure val is unchanged. Invalid input or base
 * returns first and invalid_argument. Overflow consumes all matching digits
 * and returns result_out_of_range. Linear time, constant storage, no allocation.
 */
template <typename Value, unsigned int IBase = 10,
          charconv_detail::integer_converter<Value> Converter = char_converter_t>
WJR_INTRINSIC_INLINE from_chars_result<const char *>
from_chars(const char *first, const char *last, Value &val,
           integral_constant<unsigned int, IBase> ic = {}, Converter conv = {}) noexcept {
    return _from_chars_impl(first, last, val, ic, conv);
}

/// @private Runtime dispatch for from_chars with dynamic base
template <typename Value, charconv_detail::integer_converter<Value> Converter>
WJR_INTRINSIC_INLINE from_chars_result<const char *>
from_chars_dynamic(const char *first, const char *last, Value &val, unsigned int base,
                   Converter conv) noexcept {
    if WJR_BUILTIN_CONSTANT_CONSTEXPR (WJR_BUILTIN_CONSTANT_P(base)) {
        switch (base) {
        case 2: {
            return _from_chars_impl(first, last, val, 2_u, conv);
        }
        case 10: {
            return _from_chars_impl(first, last, val, 10_u, conv);
        }
        default: {
            break;
        }
        }
    }

    return _from_chars_impl(first, last, val, base, conv);
}

/**
 * @brief Parse string to integer with runtime base
 *
 * @tparam Value Integer type (signed or unsigned)
 * @tparam IBase Integer type for base (runtime value)
 * @tparam Converter Character converter type, default char_converter_t
 * @param first Pointer to start of string
 * @param last Pointer to end of string
 * @param val Reference to store parsed value
 * @param base Numeric base (2-36, runtime value)
 * @param conv Converter instance
 * @return from_chars_result Result with ptr past last parsed char and error code
 *
 * @details Same failure and consumption rules as the compile-time overload.
 * Dispatches to optimized paths for common bases (2, 10).
 */
template <typename Value, nonbool_integral IBase,
          charconv_detail::integer_converter<Value> Converter = char_converter_t>
WJR_INTRINSIC_INLINE from_chars_result<const char *> from_chars(const char *first, const char *last,
                                                                Value &val, IBase base,
                                                                Converter conv = {}) noexcept {
    if constexpr (sizeof(IBase) > sizeof(unsigned)) {
        // Reject before narrowing. The dispatcher validates the remaining cases.
        if (WJR_UNLIKELY(base < 2 || base > 36))
            return {first, std::errc::invalid_argument};
    }
    return from_chars_dynamic(first, last, val, static_cast<unsigned>(base), conv);
}

/**
 * @brief Fast check if 8 consecutive characters are valid digits for given base
 *
 * @tparam IBase Numeric base (compile-time constant, 2-16), default 10
 * @param ptr Pointer to 8 characters
 * @return true if all 8 characters are valid digits in the given base
 *
 * @details Uses SIMD-like bitwise operations for fast validation without branches.
 */
template <unsigned int IBase = 10>
requires(IBase <= 16)
WJR_PURE WJR_INTRINSIC_INLINE bool
check_eight_digits(const char *ptr, integral_constant<unsigned int, IBase> = {}) noexcept {
    constexpr uint64_t mask = 0xF0F0F0F0'F0F0F0F0;
    constexpr uint64_t hi_expe64 = 0x30303030'30303030;
    constexpr uint64_t added = broadcast<uint8_t, uint64_t>(16 - IBase);

    const uint64_t memory = read_memory<uint64_t>(ptr);

    return ((memory & mask) & (memory + added)) == hi_expe64;
}

template <nonbool_integral IBase>
WJR_PURE WJR_INTRINSIC_INLINE bool check_eight_digits(const char *ptr, IBase base) noexcept {
    WJR_ASSERT_L2(base <= 16);

    if WJR_BUILTIN_CONSTANT_CONSTEXPR (WJR_BUILTIN_CONSTANT_P(base)) {
        switch (base) {
        case 2: {
            return check_eight_digits(ptr, 2_u);
        }
        case 8: {
            return check_eight_digits(ptr, 8_u);
        }
        case 10: {
            return check_eight_digits(ptr, 10_u);
        }
        case 16: {
            return check_eight_digits(ptr, 16_u);
        }
        default: {
            break;
        }
        }
    }

    constexpr uint64_t mask = 0xF0F0F0F0'F0F0F0F0;
    constexpr uint64_t hi_expe64 = 0x30303030'30303030;

    const uint64_t added = broadcast<uint8_t, uint64_t>(16 - base);
    const uint64_t memory = read_memory<uint64_t>(ptr);

    return ((memory & mask) & (memory + added)) == hi_expe64;
}

template <unsigned int IBase = 10>
requires(IBase <= 16)
WJR_PURE WJR_INTRINSIC_INLINE bool
check_eight_origin_digits(const char *ptr, integral_constant<unsigned int, IBase> = {}) noexcept {
    constexpr uint64_t mask = 0x80808080'80808080;
    constexpr uint64_t subtraction = broadcast<uint8_t, uint64_t>(IBase);

    const uint64_t memory = read_memory<uint64_t>(ptr);

    return (((memory - subtraction) & ~memory) & mask) != 0;
}

template <nonbool_integral IBase>
WJR_PURE WJR_INTRINSIC_INLINE bool check_eight_origin_digits(const char *ptr, IBase base) noexcept {
    WJR_ASSERT_L2(base <= 16);

    if WJR_BUILTIN_CONSTANT_CONSTEXPR (WJR_BUILTIN_CONSTANT_P(base)) {
        switch (base) {
        case 2: {
            return check_eight_origin_digits(ptr, 2_u);
        }
        case 8: {
            return check_eight_origin_digits(ptr, 8_u);
        }
        case 10: {
            return check_eight_origin_digits(ptr, 10_u);
        }
        case 16: {
            return check_eight_origin_digits(ptr, 16_u);
        }
        default: {
            break;
        }
        }
    }

    constexpr uint64_t mask = 0x80808080'80808080;

    uint64_t subtraction = broadcast<uint8_t, uint64_t>(base);
    const uint64_t memory = read_memory<uint64_t>(ptr);

    return (((memory - subtraction) & ~memory) & mask) != 0;
}

inline bool is_made_of_eight_digits_fast(const char *src) noexcept {
    return check_eight_digits(src);
}

inline uint32_t parse_eight_digits_unrolled(const char *src) noexcept {
    return _from_chars_unroll_8_fast_fn_impl_base<10>::_fast_conv(src, char_converter);
}

inline const char *skip_whitespace(const char *first, const char *last) noexcept {
    while (first != last && charconv_detail::isspace(*first))
        ++first;
    return first;
}

} // namespace wjr

#endif // WJR_FORMAT_CHARCONV_HPP__
