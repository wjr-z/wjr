# Bitset ranges

`wjr::bitset<N>` exposes its logical bits as a mutable or const C++20 random-access
range. Iteration runs from bit index zero to `N - 1`, independently of the
high-bit-first order used by `to_string()`. Reverse and const iterator accessors
are available as well.

```cpp
wjr::bitset<130> bits;
std::ranges::fill(bits, true);
std::ranges::reverse(bits);
std::ranges::sort(bits);
```

Mutable iterators return bit references. Assignment through a const proxy writes
the referenced bit; it does not make a const bitset writable. A const bitset
returns iterators that read `bool` values and cannot be output iterators.
`iter_move` reads a value, while `iter_swap` and proxy `swap` exchange bit values
without rebinding proxies. Both same-word and cross-container swaps work.

The range is sized and common, and supports the standard copy, fill, reverse,
rotate and sort algorithms. It is not contiguous: `data()` continues to expose
the backing integer words, whereas dereferencing an iterator exposes one bit.
Algorithms never visit padding bits outside the logical size. Existing
word-oriented operations such as `count()` remain available; per-bit range
algorithms do not replace those specialized operations.

The range accessors and proxy operations allocate no memory and add no state to
the bitset. Iterators and proxies borrow their bitset and must not outlive it.
Their positions must be valid for the operation being performed.

## Working with set bits and output buffers

`for_each_set_bit` visits set indices in ascending order. It skips zero words
and clears one bit per visit in a local copy of each word. It works best for
sparse sets. A compiler can vectorize a dense per-bit loop more effectively
for some operations. The visitor must leave the bitset unchanged and any
exception it throws propagates to the caller.

```cpp
wjr::bitset<130> selected, available;
selected.set(7).set(129);
available.set(7);
auto common = selected.intersection_count(available); // 1, no temporary bitset
selected.for_each_set_bit([](std::size_t index) { /* use index */ });

std::array<char, 130> text;
auto end = selected.to_chars_unchecked(text.data(), '.', '#');
```

`to_chars_unchecked` writes exactly `N` characters in the same order as
`to_string`, with no allocation or trailing null. It returns one past the last
character. The caller supplies a non-overlapping buffer of at least `N`
characters. All three operations ignore unused bits of the final word.

These three functions are WJR extensions. The output type follows the
[character requirements in the C++ working draft](https://eel.is/c++draft/strings.general)
and must permit nonthrowing assignment from a const character. The caller
supplies the capacity, so no length check or error code is needed.
Encoding costs O(N). Intersection scans the storage words once, and traversal
costs O(storage words + number of set bits), excluding the visitor. Each uses
constant auxiliary storage.
