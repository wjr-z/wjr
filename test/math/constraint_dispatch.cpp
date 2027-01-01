#include <random>

#include <wjr/format/encoding/huffman.hpp>
#include <wjr/math/integral_constant.hpp>
#include <wjr/math/random.hpp>

namespace {
struct payload {
    explicit payload(int) noexcept {}
    payload(double, double) {}
};
using leaf = wjr::huffman_leaf_node<payload>;
static_assert(std::is_nothrow_constructible_v<leaf, int>);
static_assert(std::is_constructible_v<leaf, double, double>);
static_assert(!std::is_nothrow_constructible_v<leaf, double, double>);
static_assert(!std::is_constructible_v<leaf, void *>);

struct missing_bounds {
    unsigned operator()();
};
static_assert(!wjr::uniform_random_bit_generator_v<missing_bounds>);
static_assert(!wjr::uniform_random_bit_generator_v<int>);
static_assert(wjr::uniform_random_bit_generator_v<std::mt19937>);

static_assert(!wjr::biginteger_uniform_random_bit_generator_v<missing_bounds>);
static_assert(!wjr::biginteger_uniform_random_bit_generator_v<int>);
static_assert(!wjr::biginteger_uniform_random_bit_generator_v<std::mt19937>);
static_assert(wjr::biginteger_uniform_random_bit_generator_v<std::mt19937_64>);

using namespace wjr;
static_assert(123_u == 123);
static_assert(1234_u == 1234);
static_assert(1234567_u == 1234567);
static_assert(12345678_u == 12345678);
static_assert(123456789_u == 123456789);
} // namespace
