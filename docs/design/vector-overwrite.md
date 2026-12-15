# Bounded writes to WJR vectors

Include `<wjr/vector.hpp>`. These C++20 extensions support `wjr::vector`,
`small_vector`, `fixed_vector` and `inplace_vector` of integral types other than
`bool`, or `std::byte`, using the default allocator. Storage with custom size
semantics and allocators with lifetime hooks are excluded.

```cpp
wjr::small_vector<char, 32> text;
text.push_back('#');
auto appended = text.append_and_overwrite(16, [](char *p, std::size_t n) noexcept {
    return std::to_chars(p, p + n, 123).ptr - p;
});
// appended == 3, text contains "#123"

auto size = text.overwrite_buffer([](char *p, std::size_t) noexcept {
    p[0] = 'x';
    return 1;
});
// size == 1, text contains "x"
```

This example also requires `<charconv>`. The writer contract draws on
[the standard draft's string modifiers](https://eel.is/c++draft/string.capacity).
WJR accepts a writable element count and returns the number of elements produced.
It adds no terminator. The two entry points deliberately separate replacement
from appending.

| Member | Buffer offered to the writer | Resulting size | Vector allocation |
| --- | --- | --- | --- |
| `overwrite_buffer(op) noexcept` | Whole capacity | Returned count | None |
| `append_and_overwrite(bound, op)` | Exactly `bound` elements after the original prefix | Old size plus returned count | At most one growth |

The forwarded writer must be nonthrowing when invoked with a pointer and count
passed by value. It must return a non-boolean integer by value with no more
value bits than `size_type`. The members return `size_type`. The writer runs
once even for zero space, when the pointer may be null.

- Write within the offered range and return a count from zero through its length.
  Initialize every element of that prefix before returning. Scratch writes further
  into the offered range are allowed. Treat the initial contents as uninitialized.
- Do not access the vector through another path during the call or retain the
  supplied pointer. Violating these preconditions is undefined behavior.
- Replacement invalidates all old references and iterators. Appending preserves
  earlier elements and their addresses unless growth occurs. Growth invalidates
  all references and iterators. Reacquire the end iterator after either operation.
- Insufficient fixed capacity or an unrepresentable requested size raises
  `std::length_error` before invocation. Growth can propagate allocation failure.
  In either case the vector remains unchanged. In exception-disabled builds,
  WJR's throwing paths terminate.

Default initialization starts scalar lifetimes without a zero fill. The unused
suffix is destroyed after the call. These operations have linear upper bounds
in the offered length with trivial element operations. Growth can also move the
old prefix. For a throwing producer or elements needing constructors, use the
ordinary vector modifiers.
