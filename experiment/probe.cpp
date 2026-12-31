#include <cstdio>
#include <wjr/memory/uninitialized.hpp>
struct alignas(64) X {
    X() = delete;
    X(int) noexcept {}
    X(X const &) = delete;
    ~X() {}
};
struct Y {
    Y() {};
    ~Y() noexcept(false) {}
};
struct Z {
    const int v;
};
template <class T>
void row() {
    printf("%zu %zu %d %d %d %d %d %d %d %d %d %d %d\n", sizeof(T), alignof(T),
           std::is_default_constructible_v<T>, std::is_trivially_default_constructible_v<T>,
           std::is_trivially_destructible_v<T>, std::is_trivially_copyable_v<T>,
           std::is_nothrow_default_constructible_v<T>, std::is_nothrow_destructible_v<T>,
           std::is_copy_constructible_v<T>, std::is_move_constructible_v<T>,
           std::is_copy_assignable_v<T>, std::is_move_assignable_v<T>,
           int(wjr::get_relocate_mode_v<T>));
}
template <class T>
void check() {
    row<wjr::uninitialized<T>>();
    row<wjr::lazy_initialized<T>>();
}
int main() {
    check<int>();
    check<const int>();
    check<volatile int>();
    check<double>();
    check<X>();
    check<Y>();
    check<Z>();
}
extern "C" void empty_slot(void *p) { ::new (p) wjr::uninitialized<X>; }
extern "C" int roundtrip(int x) {
    wjr::uninitialized<int> t;
    t.emplace(x);
    int y = *t;
    t.reset();
    return y;
}
