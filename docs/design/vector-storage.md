# Storage policies for `basic_vector`

A policy owns the representation. The vector constructs and destroys the live
elements and passes its rebound allocator to storage operations. Inheriting
`vector_storage_traits<T, Alloc>` supplies the usual aliases, including
`storage_traits_type`. Existing policies can still supply the aliases themselves.

## Minimal fixed buffer

This example supports default construction, inspection, append within capacity,
clear and destruction. It uses an array of trivial integers so destroying the
array needs no extra lifetime tracking.

```cpp
#include <memory>
#include <wjr/vector.hpp>

struct four_ints : wjr::vector_storage_traits<int, std::allocator<int>> {
    using is_reallocatable = std::false_type;
    int elements[4];
    size_type used = 0;

    pointer data() noexcept { return elements; }
    const_pointer data() const noexcept { return elements; }
    size_type &size() noexcept { return used; }
    size_type size() const noexcept { return used; }
    static constexpr size_type capacity() noexcept { return 4; }
    static void deallocate(allocator_type &) noexcept {}
};

void example() {
    wjr::basic_vector<four_ints> v;
    v.emplace_back(42);
    v.clear();
}
```

The initial state must be empty and default construction must be nonthrowing.
The live elements occupy the first `size()` positions of contiguous storage,
with `size() <= capacity()`. Keep enough space before appending to a fixed
buffer. For nontrivial elements, use uninitialized storage and follow the
lifetime rules in `inplace_vector_storage`. A mutable size may be an assignable
proxy. A const owner must expose readable size, capacity and data.

## Operations and ownership

| Operation | Storage responsibility |
| --- | --- |
| Allocate | `uninitialized_construct(other, size, capacity, al)` prepares storage and metadata in `other`. Clean up partial allocation on failure. |
| Transfer | `take_storage(other, al)` takes ownership and leaves the source safe to destroy. |
| Swap | `swap_storage(other, al)` exchanges the representations. |
| Release | `deallocate(al)` releases storage after element destruction. Cleanup must not throw. |
| Optional hooks | `empty() const`, `shrink_to_fit()`, `deallocate_nonnull(al)` and `destroy_and_deallocate(al)` override the corresponding generic operations. |

A policy can supply `grow_storage_type` for temporary allocations. For example,
a small vector can transfer a heap allocation without moving inline elements.
Declare `noexcept` separately for each overload. The vector uses the transfer
contract for the actual source type when selecting relocation or rollback.

The internal `vector_detail::storage` concept checks the common representation.
`vector_detail::storage_capabilities` checks operations as needed using lvalue
receivers. Satisfying the concept alone does not imply support for every modifier,
move or swap. The tests in `test/container/vector_storage_traits.cpp` show both
the minimal policy and optional hooks.
