/**
 * @file container/bitset.hpp
 * @brief Fixed-size bitset container
 * @author wjr
 *
 * Provides a std::bitset-like container with optimized operations.
 */

#ifndef WJR_CONTAINER_BITSET_HPP__
#define WJR_CONTAINER_BITSET_HPP__

#include <algorithm>
#include <bit>
#include <functional>
#include <iosfwd>
#include <iterator>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>

#include <wjr/math/bit.hpp>
#include <wjr/math/bitwise.hpp>
#include <wjr/math/shift.hpp>
#include <wjr/memory/detail.hpp>
#include <wjr/type_traits.hpp>

#include <fmt/format.h>

namespace wjr {

namespace bitset_detail {
// [strings.general] character requirements, plus writable output for the noexcept encoder.
template <typename T>
concept output_character =
    !std::is_array_v<T> && std::is_trivially_copyable_v<T> && std::is_standard_layout_v<T> &&
    std::is_trivially_default_constructible_v<T> && std::is_nothrow_assignable_v<T &, const T &>;

// On baseline MSVC the STL dispatches to POPCNT at runtime. Import the overload
// directly so the compiler can inline it inside the word loop.
#if defined(WJR_COMPILER_MSVC) && defined(WJR_ARCH_X86) && !WJR_HAS_BUILTIN(POPCOUNT) &&           \
    defined(__cpp_lib_bitops) && __cpp_lib_bitops >= 201907L
using std::popcount;
#else
using wjr::popcount;
#endif
} // namespace bitset_detail

template <size_t N>
class bitset;

template <typename Bitset>
class bitset_const_iterator {
    template <size_t _N>
    friend class bitset;

public:
    using iterator_category = std::random_access_iterator_tag;
    using iterator_concept = std::random_access_iterator_tag;
    using value_type = bool;
    using difference_type = std::ptrdiff_t;
    using pointer = void;
    using reference = bool;

    bitset_const_iterator() = default;
    bitset_const_iterator(const bitset_const_iterator &) = default;
    bitset_const_iterator(bitset_const_iterator &&) = default;
    bitset_const_iterator &operator=(const bitset_const_iterator &) = default;
    bitset_const_iterator &operator=(bitset_const_iterator &&) = default;
    ~bitset_const_iterator() = default;

    constexpr reference operator*() const noexcept { return m_bitset->test(m_pos); }

    constexpr bitset_const_iterator &operator++() noexcept {
        ++m_pos;
        return *this;
    }

    constexpr bitset_const_iterator operator++(int) noexcept {
        auto tmp = *this;
        ++*this;
        return tmp;
    }

    constexpr bitset_const_iterator &operator--() noexcept {
        --m_pos;
        return *this;
    }

    constexpr bitset_const_iterator operator--(int) noexcept {
        auto tmp = *this;
        --*this;
        return tmp;
    }

    constexpr bitset_const_iterator &operator+=(difference_type n) noexcept {
        m_pos += n;
        return *this;
    }

    constexpr bitset_const_iterator operator+(difference_type n) const noexcept {
        auto tmp = *this;
        return tmp += n;
    }

    friend constexpr bitset_const_iterator operator+(difference_type n,
                                                     const bitset_const_iterator &rhs) noexcept {
        return rhs + n;
    }

    constexpr bitset_const_iterator &operator-=(difference_type n) noexcept {
        m_pos -= n;
        return *this;
    }

    constexpr bitset_const_iterator operator-(difference_type n) const noexcept {
        auto tmp = *this;
        return tmp -= n;
    }

    constexpr difference_type operator-(const bitset_const_iterator &rhs) const noexcept {
        return m_pos - rhs.m_pos;
    }

    constexpr reference operator[](difference_type n) const noexcept { return *(*this + n); }

    constexpr bool operator==(const bitset_const_iterator &rhs) const noexcept {
        return m_pos == rhs.m_pos;
    }

    constexpr bool operator!=(const bitset_const_iterator &rhs) const noexcept {
        return !(*this == rhs);
    }

    constexpr bool operator<(const bitset_const_iterator &rhs) const noexcept {
        return m_pos < rhs.m_pos;
    }

    constexpr bool operator>(const bitset_const_iterator &rhs) const noexcept {
        return rhs < *this;
    }

    constexpr bool operator<=(const bitset_const_iterator &rhs) const noexcept {
        return !(rhs < *this);
    }

    constexpr bool operator>=(const bitset_const_iterator &rhs) const noexcept {
        return !(*this < rhs);
    }

protected:
    constexpr bitset_const_iterator(const Bitset *_bitset, size_t _pos) noexcept
        : m_bitset(const_cast<Bitset *>(_bitset)), m_pos(_pos) {}

    Bitset *m_bitset;
    size_t m_pos;
};

template <typename Bitset>
class bitset_iterator : public bitset_const_iterator<Bitset> {
    template <size_t _N>
    friend class bitset;

    using Mybase = bitset_const_iterator<Bitset>;

public:
    using iterator_category = typename Mybase::iterator_category;
    using value_type = typename Mybase::value_type;
    using difference_type = typename Mybase::difference_type;
    using pointer = typename Mybase::pointer;
    using reference = typename Bitset::reference;

    using Mybase::Mybase;
    using Mybase::operator-;

    constexpr reference operator*() const noexcept { return (*this->m_bitset)[this->m_pos]; }

    constexpr bitset_iterator &operator++() noexcept {
        Mybase::operator++();
        return *this;
    }

    constexpr bitset_iterator operator++(int) noexcept {
        auto tmp = *this;
        ++*this;
        return tmp;
    }

    constexpr bitset_iterator &operator--() noexcept {
        Mybase::operator--();
        return *this;
    }

    constexpr bitset_iterator operator--(int) noexcept {
        auto tmp = *this;
        --*this;
        return tmp;
    }

    constexpr bitset_iterator &operator+=(difference_type n) noexcept {
        Mybase::operator+=(n);
        return *this;
    }

    constexpr bitset_iterator operator+(difference_type n) const noexcept {
        auto tmp = *this;
        return tmp += n;
    }

    friend constexpr bitset_iterator operator+(difference_type n,
                                               const bitset_iterator &rhs) noexcept {
        return rhs + n;
    }

    constexpr bitset_iterator &operator-=(difference_type n) noexcept {
        Mybase::operator-=(n);
        return *this;
    }

    constexpr bitset_iterator operator-(difference_type n) const noexcept {
        auto tmp = *this;
        return tmp -= n;
    }

    constexpr reference operator[](difference_type n) const noexcept { return *(*this + n); }

    /// @brief Read the bit value, without retaining a proxy into the container.
    friend constexpr bool iter_move(bitset_iterator iter) noexcept { return *iter; }

    /// @brief Exchange the pointed-to bits, including bits in the same storage word.
    friend constexpr void iter_swap(bitset_iterator lhs, bitset_iterator rhs) noexcept {
        const bool value = *lhs;
        *lhs = static_cast<bool>(*rhs);
        *rhs = value;
    }
};

template <size_t N>
class bitset {
    static constexpr size_t bits = N <= 32 ? 32 : 64;
    static constexpr size_t bytes_size = (N + bits - 1) / bits;
    static constexpr bool full = N == bytes_size * bits;
    static constexpr bool fast_memset =
        bytes_size >= 4 && N <= 1024 && is_zero_or_single_bit(bytes_size);
    using bit_type = std::conditional_t<N <= 32, uint32_t, uint64_t>;
    static constexpr bit_type maxn = static_cast<bit_type>(in_place_max);
    static constexpr bit_type mask =
        full ? maxn : ((static_cast<bit_type>(1) << (N % bits)) - static_cast<bit_type>(1));
    static constexpr size_t rest_bits = N % bits;

public:
    using iterator = bitset_iterator<bitset>;
    using const_iterator = bitset_const_iterator<bitset>;
    using reverse_iterator = std::reverse_iterator<iterator>;
    using const_reverse_iterator = std::reverse_iterator<const_iterator>;

    constexpr bitset() noexcept : m_data() {}
    constexpr explicit bitset(default_construct_t) noexcept {}

    bitset(const bitset &) = default;
    bitset(bitset &&) = default;
    bitset &operator=(const bitset &) = default;
    bitset &operator=(bitset &&) = default;
    ~bitset() = default;

    constexpr bitset(uint64_t val) noexcept {
        if constexpr (N < 64) {
            m_data[0] = static_cast<bit_type>(val) & mask;
        } else if constexpr (N == 64) {
            m_data[0] = val;
        } else {
            if constexpr (fast_memset) {
                std::fill_n(m_data, bytes_size, 0);
                m_data[0] = val;
            } else {
                m_data[0] = val;
                std::fill_n(m_data + 1, bytes_size - 1, 0);
            }
        }
    }

    template <typename Char, typename Traits>
    constexpr explicit bitset(std::basic_string_view<Char, Traits> str, size_t pos = 0,
                              size_t n = size_t(-1), Char zero = Char('0'), Char one = Char('1'));

    template <typename Char>
    constexpr explicit bitset(const Char *str, size_t n = size_t(-1), Char zero = Char('0'),
                              Char one = Char('1'))
        : bitset(std::basic_string_view<Char>(str), 0, n, zero, one) {}

    friend constexpr bool operator==(const bitset &lhs, const bitset &rhs) noexcept {
        return std::equal(lhs.m_data, lhs.m_data + bytes_size, rhs.m_data);
    }

    friend constexpr bool operator!=(const bitset &lhs, const bitset &rhs) noexcept {
        return !(lhs == rhs);
    }

    class reference {
        friend class bitset;

    public:
        reference() = delete;
        reference(const reference &) = default;
        reference(reference &&) = default;
        constexpr reference &operator=(const reference &other) noexcept {
            return *this = static_cast<bool>(other);
        }
        constexpr reference &operator=(reference &&other) noexcept {
            return *this = static_cast<bool>(other);
        }
        ~reference() = default;

        constexpr reference &operator=(bool value) noexcept {
            m_bitset->set(m_pos, value);
            return *this;
        }

        /// @brief Assign through a const proxy, as required by C++20 output iterators.
        constexpr const reference &operator=(bool value) const noexcept {
            m_bitset->set(m_pos, value);
            return *this;
        }

        constexpr const reference &operator=(const reference &other) const noexcept {
            return *this = static_cast<bool>(other);
        }

        /// @brief Exchange bit values rather than the proxy's container and position.
        friend constexpr void swap(reference lhs, reference rhs) noexcept {
            const bool value = lhs;
            lhs = static_cast<bool>(rhs);
            rhs = value;
        }

        constexpr operator bool() const noexcept { return m_bitset->test(m_pos); }

        constexpr bool operator~() const noexcept { return !m_bitset->test(m_pos); }

        constexpr reference &flip() noexcept {
            m_bitset->flip(m_pos);
            return *this;
        }

    private:
        constexpr reference(const bitset *_bitset, size_t _pos) noexcept
            : m_bitset(const_cast<bitset *>(_bitset)), m_pos(_pos) {}

        bitset *m_bitset;
        size_t m_pos;
    };

    constexpr bool operator[](size_t pos) const noexcept { return test(pos); }
    constexpr reference operator[](size_t pos) noexcept { return reference(this, pos); }

    constexpr bool test(size_t pos) const noexcept {
        if constexpr (bytes_size == 1) {
            return ((m_data[0] >> pos) & 1) != 0;
        } else {
            return ((m_data[pos / bits] >> (pos % bits)) & 1) != 0;
        }
    }

    constexpr static size_t size() noexcept { return N; }

    /// @brief Iterate logical bits from index zero to N; padding bits are excluded.
    constexpr iterator begin() noexcept { return iterator(this, 0); }
    constexpr const_iterator begin() const noexcept { return const_iterator(this, 0); }
    constexpr const_iterator cbegin() const noexcept { return begin(); }
    constexpr iterator end() noexcept { return iterator(this, N); }
    constexpr const_iterator end() const noexcept { return const_iterator(this, N); }
    constexpr const_iterator cend() const noexcept { return end(); }
    constexpr reverse_iterator rbegin() noexcept { return reverse_iterator(end()); }
    constexpr const_reverse_iterator rbegin() const noexcept {
        return const_reverse_iterator(end());
    }
    constexpr const_reverse_iterator crbegin() const noexcept { return rbegin(); }
    constexpr reverse_iterator rend() noexcept { return reverse_iterator(begin()); }
    constexpr const_reverse_iterator rend() const noexcept {
        return const_reverse_iterator(begin());
    }
    constexpr const_reverse_iterator crend() const noexcept { return rend(); }

    constexpr bitset &operator&=(const bitset &other) noexcept {
        math::and_n(m_data, m_data, other.m_data, bytes_size);
        return *this;
    }

    constexpr bitset &operator|=(const bitset &other) noexcept {
        math::or_n(m_data, m_data, other.m_data, bytes_size);
        return *this;
    }

    constexpr bitset &operator^=(const bitset &other) noexcept {
        math::xor_n(m_data, m_data, other.m_data, bytes_size);
        return *this;
    }

    constexpr bitset operator~() const noexcept {
        bitset ret(default_construct);
        for (size_t i = 0; i < bytes_size; ++i) {
            ret.m_data[i] = ~m_data[i];
        }

        if constexpr (!full) {
            ret.m_data[bytes_size - 1] &= mask;
        }

        return ret;
    }

    constexpr bitset &set() noexcept {
        if constexpr (full) {
            std::fill_n(m_data, bytes_size, maxn);
        } else {
            if constexpr (fast_memset) {
                std::fill_n(m_data, bytes_size, maxn);
            } else {
                std::fill_n(m_data, bytes_size - 1, maxn);
            }
            m_data[bytes_size - 1] = mask;
        }
        return *this;
    }

    constexpr bitset &set(size_t pos, bool value = true) noexcept {
        WJR_ASSERT_L2(pos < N);

        bit_type *word;
        bit_type set_byte;

        if constexpr (bytes_size == 1) {
            word = std::addressof(m_data[0]);
            set_byte = static_cast<bit_type>(1) << pos;

        } else {
            word = std::addressof(m_data[pos / bits]);
            set_byte = static_cast<bit_type>(1) << (pos % bits);
        }

        if (value) {
            *word |= set_byte;
        } else {
            *word &= ~set_byte;
        }

        return *this;
    }

    constexpr bitset &reset() noexcept {
        std::fill_n(m_data, bytes_size, 0);
        return *this;
    }
    constexpr bitset &reset(size_t pos) noexcept { return set(pos, false); }

    constexpr bitset &flip() noexcept {
        for (size_t i = 0; i < bytes_size; ++i) {
            m_data[i] = ~m_data[i];
        }

        if constexpr (!full) {
            m_data[bytes_size - 1] &= mask;
        }

        return *this;
    }

    constexpr bitset &flip(size_t pos) noexcept {
        m_data[pos / bits] ^= static_cast<bit_type>(1) << (pos % bits);
        return *this;
    }

    friend constexpr bitset operator|(const bitset &lhs, const bitset &rhs) noexcept {
        bitset ret(default_construct);
        math::or_n(ret.m_data, lhs.m_data, rhs.m_data, bytes_size);
        return ret;
    }

    friend constexpr bitset operator&(const bitset &lhs, const bitset &rhs) noexcept {
        bitset ret(default_construct);
        math::and_n(ret.m_data, lhs.m_data, rhs.m_data, bytes_size);
        return ret;
    }

    friend constexpr bitset operator^(const bitset &lhs, const bitset &rhs) noexcept {
        bitset ret(default_construct);
        math::xor_n(ret.m_data, lhs.m_data, rhs.m_data, bytes_size);
        return ret;
    }

    WJR_PURE constexpr bool all() const noexcept {
        for (size_t i = 0; i < bytes_size - 1; ++i) {
            if (m_data[i] != maxn)
                return false;
        }

        return m_data[bytes_size - 1] == mask;
    }

    WJR_PURE constexpr bool any() const noexcept {
        for (size_t i = 0; i < bytes_size; ++i) {
            if (m_data[i] != 0) {
                return true;
            }
        }

        return false;
    }

    WJR_PURE constexpr bool none() const noexcept { return !any(); }

    WJR_PURE constexpr size_t count() const noexcept {
        size_t cnt = 0;
        for (size_t i = 0; i < bytes_size; ++i) {
            cnt += bitset_detail::popcount(m_data[i]);
        }

        return cnt;
    }

    /// @brief Count common set bits without materializing a temporary bitset.
    WJR_PURE constexpr size_t intersection_count(const bitset &other) const noexcept {
        size_t cnt = 0;
        for (size_t i = 0; i < bytes_size; ++i) {
            cnt += bitset_detail::popcount(_logical_word(i) & other.m_data[i]);
        }
        return cnt;
    }

    /// @brief Visit set bit indices in ascending order. The visitor must not mutate this bitset.
    template <typename F>
    requires std::invocable<F &, size_t>
    constexpr void for_each_set_bit(F &&visit) const
        noexcept(std::is_nothrow_invocable_v<F &, size_t>) {
        for (size_t i = 0; i < bytes_size; ++i) {
            for (auto word = _logical_word(i); word != 0; word = clear_lowbit(word)) {
                std::invoke(visit, i * bits + wjr::ctz(word));
            }
        }
    }

    WJR_PURE constexpr size_t countr_one() const noexcept {
        for (size_t i = 0; i < bytes_size - 1; ++i) {
            int pos = wjr::countr_one(m_data[i]);
            if (pos != bits) {
                return i * bits + pos;
            }
        }

        return (bytes_size - 1) * bits + wjr::countr_one(m_data[bytes_size - 1]);
    }

    /**
     * @brief Shift left, clearing all bits when offset >= N.
     * @todo Use lshfit_n to optimize.
     */
    constexpr bitset &operator<<=(size_t offset) noexcept;

    /**
     * @brief Shift right, clearing all bits when offset >= N.
     * @todo Use rshfit_n to optimize.
     */
    constexpr bitset &operator>>=(size_t offset) noexcept;

    friend constexpr bitset operator<<(const bitset &bs, size_t offset) noexcept {
        bitset ret(bs);
        ret <<= offset;
        return ret;
    }

    friend constexpr bitset operator>>(const bitset &bs, size_t offset) noexcept {
        bitset ret(bs);
        ret >>= offset;
        return ret;
    }

    /// @brief Write N characters, most significant bit first, without a terminator.
    /// @pre The output has room for N characters and does not overlap this bitset.
    template <bitset_detail::output_character Char>
    constexpr Char *to_chars_unchecked(Char *out, const Char elem0 = static_cast<Char>('0'),
                                       const Char elem1 = static_cast<Char>('1')) const noexcept {
        size_t i = 0;
        if constexpr (std::is_same_v<Char, char> && N >= 8 && is_little_endian) {
            if (!std::is_constant_evaluated()) {
                const auto bytes = std::as_bytes(std::span(m_data));
                for (; i + 8 <= N; i += 8) {
                    const auto byte = std::to_integer<uint8_t>(bytes[i / 8]);
                    write_memory(out + N - i - 8, _expand_byte(byte, elem0, elem1));
                }
            }
        }
        for (; i < N; ++i) {
            out[N - 1 - i] = test(i) ? elem1 : elem0;
        }
        return out + N;
    }

    template <typename Char = char, typename Traits = std::char_traits<Char>,
              typename Alloc = std::allocator<Char>>
    WJR_CONSTEXPR20 std::basic_string<Char, Traits, Alloc>
    to_string(const Char elem0 = static_cast<Char>('0'),
              const Char elem1 = static_cast<Char>('1')) const {
#if defined(__cpp_lib_string_resize_and_overwrite) &&                                              \
    __cpp_lib_string_resize_and_overwrite >= 202110L
        std::basic_string<Char, Traits, Alloc> str;
        str.resize_and_overwrite(N, [&](Char *out, size_t) noexcept {
            to_chars_unchecked(out, elem0, elem1);
            return N;
        });
#else
        std::basic_string<Char, Traits, Alloc> str(N, elem0);
        to_chars_unchecked(str.data(), elem0, elem1);
#endif
        return str;
    }

    constexpr bit_type *data() noexcept { return m_data; }
    constexpr const bit_type *data() const noexcept { return m_data; }

private:
    static constexpr uint64_t _expand_byte(uint8_t byte, unsigned char zero,
                                           unsigned char one) noexcept {
        // Copies spaced nine bits apart put bits 7..0 at the top of successive bytes.
        constexpr uint64_t ones = 0x0101010101010101ull;
        const auto lanes = ((byte * 0x8040201008040201ull) >> 7) & ones;
        return (zero * ones) ^ (lanes * (zero ^ one));
    }

    constexpr bit_type _logical_word(size_t i) const noexcept {
        if constexpr (!full) {
            if (i == bytes_size - 1) {
                return m_data[i] & mask;
            }
        }
        return m_data[i];
    }

    bit_type m_data[bytes_size];
};

template <size_t N>
template <typename Char, typename Traits>
constexpr bitset<N>::bitset(std::basic_string_view<Char, Traits> str, size_t pos, size_t n,
                            Char zero, Char one) {
    str = str.substr(pos, n);
    auto count = std::min(N, str.size());
    const auto *last = str.data() + count;
    const auto parse_word = [&](size_t width) {
        bit_type word = 0;
        for (size_t i = 0; i < width; ++i) {
            const auto ch = *--last;
            if (Traits::eq(ch, one)) {
                word |= bit_type(1) << i;
            } else if (!Traits::eq(ch, zero)) {
                WJR_THROW(std::invalid_argument("invalid bitset char"));
            }
        }
        return word;
    };

    auto *out = m_data;
    while (count >= bits) {
        *out++ = parse_word(bits);
        count -= bits;
    }
    if (count != 0) {
        *out++ = parse_word(count);
    }
    std::fill(out, m_data + bytes_size, bit_type(0));
}

template <size_t N>
constexpr bitset<N> &bitset<N>::operator<<=(size_t offset) noexcept {
    if (WJR_UNLIKELY(offset == 0)) {
        return *this;
    }

    if (WJR_UNLIKELY(offset >= N)) {
        return reset();
    }

    if constexpr (bytes_size > 1) {
        if (WJR_UNLIKELY(offset >= bits)) {
            const auto words = offset / bits;
            std::copy_backward(m_data, m_data + bytes_size - words, m_data + bytes_size);
            std::fill_n(m_data, words, 0);
            offset %= bits;
            if (offset == 0) {
                if constexpr (!full) {
                    m_data[bytes_size - 1] &= mask;
                }
                return *this;
            }
        }
    }

    bit_type low = m_data[0];
    m_data[0] <<= offset;

    if constexpr (bytes_size & 1) {
        if constexpr (bytes_size == 1) {
            if constexpr (!full) {
                m_data[0] &= mask;
            }
        } else {
            if constexpr (full) {
                for (size_t i = 1; i != bytes_size; i += 2) {
                    bit_type now = m_data[i];
                    m_data[i] = shld(now, low, offset);
                    low = m_data[i + 1];
                    m_data[i + 1] = shld(low, now, offset);
                }
            } else {
                for (size_t i = 1; i < bytes_size - 2; i += 2) {
                    bit_type now = m_data[i];
                    m_data[i] = shld(now, low, offset);
                    low = m_data[i + 1];
                    m_data[i + 1] = shld(low, now, offset);
                }

                bit_type now = m_data[bytes_size - 2];
                m_data[bytes_size - 2] = shld(now, low, offset);
                low = m_data[bytes_size - 1];
                m_data[bytes_size - 1] = shld(low, now, offset) & mask;
            }
        }
    } else {
        for (size_t i = 1; i != bytes_size - 1; i += 2) {
            bit_type now = m_data[i];
            m_data[i] = shld(now, low, offset);
            low = m_data[i + 1];
            m_data[i + 1] = shld(low, now, offset);
        }

        m_data[bytes_size - 1] = shld(m_data[bytes_size - 1], low, offset) & mask;
    }

    return *this;
}

template <size_t N>
constexpr bitset<N> &bitset<N>::operator>>=(size_t offset) noexcept {
    if (WJR_UNLIKELY(offset == 0)) {
        return *this;
    }

    if (WJR_UNLIKELY(offset >= N)) {
        return reset();
    }

    if constexpr (bytes_size > 1) {
        if (WJR_UNLIKELY(offset >= bits)) {
            const auto words = offset / bits;
            std::copy(m_data + words, m_data + bytes_size, m_data);
            std::fill_n(m_data + bytes_size - words, words, 0);
            offset %= bits;
            if (offset == 0) {
                return *this;
            }
        }
    }

    bit_type high = m_data[bytes_size - 1];
    m_data[bytes_size - 1] >>= offset;

    if constexpr (bytes_size & 1) {
        if constexpr (bytes_size != 1) {
            if constexpr (full) {
                for (size_t i = bytes_size - 1; i != 0; i -= 2) {
                    bit_type now = m_data[i - 1];
                    m_data[i - 1] = shrd(now, high, offset);
                    high = m_data[i - 2];
                    m_data[i - 2] = shrd(high, now, offset);
                }
            } else {
                for (size_t i = bytes_size - 1; i != 2; i -= 2) {
                    bit_type now = m_data[i - 1];
                    m_data[i - 1] = shrd(now, high, offset);
                    high = m_data[i - 2];
                    m_data[i - 2] = shrd(high, now, offset);
                }

                bit_type now = m_data[1];
                m_data[1] = shrd(now, high, offset);
                high = m_data[0];
                m_data[0] = shrd(high, now, offset);
            }
        }
    } else {
        for (size_t i = bytes_size - 1; i != 1; i -= 2) {
            bit_type now = m_data[i - 1];
            m_data[i - 1] = shrd(now, high, offset);
            high = m_data[i - 2];
            m_data[i - 2] = shrd(high, now, offset);
        }

        m_data[0] = shrd(m_data[0], high, offset);
    }

    return *this;
}

template <typename Char, typename Traits, size_t N>
std::basic_ostream<Char, Traits> &operator<<(std::basic_ostream<Char, Traits> &os,
                                             const bitset<N> &bs) {
    return os << bs.to_string(os.widen('0'), os.widen('1'));
}

} // namespace wjr

namespace fmt {
template <size_t N, typename Char>
struct formatter<wjr::bitset<N>, Char> : nested_formatter<std::basic_string_view<Char>, Char> {
private:
    // Functor because C++11 doesn't support generic lambdas.
    struct writer {
        const wjr::bitset<N> &bs;

        template <typename OutputIt>
        FMT_CONSTEXPR auto operator()(OutputIt out) -> OutputIt {
            for (auto pos = N; pos > 0; --pos) {
                out = detail::write<Char>(out, bs[pos - 1] ? Char('1') : Char('0'));
            }

            return out;
        }
    };

public:
    template <typename FormatContext>
    auto format(const wjr::bitset<N> &bs, FormatContext &ctx) const -> decltype(ctx.out()) {
        return this->write_padded(ctx, writer{bs});
    }
};
} // namespace fmt

#endif // WJR_CONTAINER_BITSET_HPP__
