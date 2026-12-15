#include "detail.hpp"

#include <array>
#include <random>
#include <ranges>
#include <span>

#include <wjr/bitset.hpp>
#include <wjr/vector.hpp>

using namespace wjr;

template <typename T>
static void wjr_vector_default_construct(benchmark::State &state) {
    for (auto _ : state) {
        vector<T> vec;
        benchmark::DoNotOptimize(vec);
    }
}

template <typename T>
static void wjr_vector_construct_with_size(benchmark::State &state) {
    size_t n = state.range(0);

    for (auto _ : state) {
        vector<T> vec(n);
        benchmark::DoNotOptimize(vec);
    }
}

template <typename T>
static void wjr_vector_construct_with_size_and_value(benchmark::State &state) {
    size_t n = state.range(0);
    T value{};

    for (auto _ : state) {
        vector<T> vec(n, value);
        benchmark::DoNotOptimize(vec);
    }
}

template <typename T>
static void wjr_vector_copy_construct(benchmark::State &state) {
    size_t n = state.range(0);
    vector<T> vec(n);

    for (auto _ : state) {
        vector<T> copy(vec);
        benchmark::DoNotOptimize(copy);
    }
}

template <typename T>
static void wjr_vector_move_round_trip(benchmark::State &state) {
    size_t n = state.range(0);
    vector<T> vec(n);

    for (auto _ : state) {
        vector<T> copy(std::move(vec));
        benchmark::DoNotOptimize(copy);
        vec = std::move(copy);
        benchmark::DoNotOptimize(vec);
    }
}

template <typename T>
static void wjr_vector_emplace_back(benchmark::State &state) {
    size_t n = state.range(0);

    for (auto _ : state) {
        vector<T> vec;
        for (size_t i = 0; i < n; ++i) {
            vec.emplace_back();
        }
        benchmark::DoNotOptimize(vec);
    }
}

enum class vector_write { checked, unchecked, range, filter_resize };

template <vector_write Mode>
static void wjr_vector_reserved(benchmark::State &state) {
    const auto n = static_cast<size_t>(state.range(0));
    std::mt19937 random(42);
    vector<uint32_t> input(n, default_construct);
    for (auto &x : input) {
        x = random();
    }
    vector<uint32_t> out;
    out.reserve(n);
    const auto transform = [](uint32_t x) { return x * 3u + 7u; };
    for (auto _ : state) {
        out.clear();
        if constexpr (Mode == vector_write::range) {
            out.append_range(std::span(input.data(), n) | std::views::transform(transform));
        } else if constexpr (Mode == vector_write::filter_resize) {
            out.resize(n, default_construct);
            auto *dst = out.data();
            size_t written = 0;
            for (auto x : input) {
                if (x & 1u) {
                    dst[written++] = transform(x);
                }
            }
            out.truncate(written);
        } else {
            for (auto x : input) {
                if constexpr (Mode == vector_write::checked) {
                    out.emplace_back(transform(x));
                } else {
                    out.unchecked_emplace_back(transform(x));
                }
            }
        }
        benchmark::DoNotOptimize(out);
        benchmark::ClobberMemory();
    }
}

BENCHMARK(wjr_vector_reserved<vector_write::checked>)->Arg(64)->Arg(4096);
BENCHMARK(wjr_vector_reserved<vector_write::unchecked>)->Arg(64)->Arg(4096);
BENCHMARK(wjr_vector_reserved<vector_write::range>)->Arg(64)->Arg(4096);
BENCHMARK(wjr_vector_reserved<vector_write::filter_resize>)->Arg(64)->Arg(4096);

BENCHMARK(wjr_vector_default_construct<int>);
BENCHMARK(wjr_vector_default_construct<double>);
BENCHMARK(wjr_vector_default_construct<std::string>);

BENCHMARK(wjr_vector_construct_with_size<int>)->NORMAL_TESTS(1, 2, 1 << 6);
BENCHMARK(wjr_vector_construct_with_size<double>)->NORMAL_TESTS(1, 2, 1 << 6);
BENCHMARK(wjr_vector_construct_with_size<std::string>)->NORMAL_TESTS(1, 2, 1 << 6);

BENCHMARK(wjr_vector_construct_with_size_and_value<int>)->NORMAL_TESTS(1, 2, 1 << 6);
BENCHMARK(wjr_vector_construct_with_size_and_value<double>)->NORMAL_TESTS(1, 2, 1 << 6);
BENCHMARK(wjr_vector_construct_with_size_and_value<std::string>)->NORMAL_TESTS(1, 2, 1 << 6);

BENCHMARK(wjr_vector_copy_construct<int>)->NORMAL_TESTS(1, 2, 1 << 6);
BENCHMARK(wjr_vector_copy_construct<double>)->NORMAL_TESTS(1, 2, 1 << 6);
BENCHMARK(wjr_vector_copy_construct<std::string>)->NORMAL_TESTS(1, 2, 1 << 6);

BENCHMARK(wjr_vector_move_round_trip<int>)->NORMAL_TESTS(1, 2, 1 << 6);
BENCHMARK(wjr_vector_move_round_trip<double>)->NORMAL_TESTS(1, 2, 1 << 6);
BENCHMARK(wjr_vector_move_round_trip<std::string>)->NORMAL_TESTS(1, 2, 1 << 6);

BENCHMARK(wjr_vector_emplace_back<int>)->NORMAL_TESTS(1, 2, 1 << 6);
BENCHMARK(wjr_vector_emplace_back<double>)->NORMAL_TESTS(1, 2, 1 << 6);
BENCHMARK(wjr_vector_emplace_back<std::string>)->NORMAL_TESTS(1, 2, 1 << 6);

namespace {

template <bool Sparse>
void wjr_bitset_visit(benchmark::State &state) {
    bitset<4096> values;
    std::mt19937 rng(42);
    for (size_t i = 0; i < values.size(); ++i)
        values.set(i, rng() % state.range(0) == 0);
    benchmark::DoNotOptimize(values.data());
    for (auto _ : state) {
        benchmark::ClobberMemory();
        size_t sum = 0;
        if constexpr (Sparse) {
            values.for_each_set_bit([&](size_t i) { sum += i; });
        } else {
            for (size_t i = 0; i < values.size(); ++i)
                if (values.test(i))
                    sum += i;
        }
        benchmark::DoNotOptimize(sum);
    }
}

template <size_t N, bool Fused>
void wjr_bitset_intersection(benchmark::State &state) {
    bitset<N> a, b;
    std::mt19937 rng(42);
    for (size_t i = 0; i < N; ++i) {
        a.set(i, rng() & 1);
        b.set(i, rng() & 1);
    }
    benchmark::DoNotOptimize(a.data());
    benchmark::DoNotOptimize(b.data());
    for (auto _ : state) {
        benchmark::ClobberMemory();
        auto count = Fused ? a.intersection_count(b) : (a & b).count();
        benchmark::DoNotOptimize(count);
    }
}

template <size_t N, bool UseBuffer>
void wjr_bitset_format(benchmark::State &state) {
    bitset<N> bits;
    std::mt19937 rng(42);
    for (size_t i = 0; i < N; ++i)
        bits.set(i, rng() & 1);
    benchmark::DoNotOptimize(bits.data());
    std::array<char, N> buffer;
    for (auto _ : state) {
        if constexpr (UseBuffer) {
            bits.to_chars_unchecked(buffer.data());
            benchmark::DoNotOptimize(buffer);
        } else {
            auto str = bits.to_string();
            benchmark::DoNotOptimize(str);
        }
        benchmark::ClobberMemory();
    }
}

BENCHMARK(wjr_bitset_visit<false>)->Arg(2)->Arg(64);
BENCHMARK(wjr_bitset_visit<true>)->Arg(2)->Arg(64);
BENCHMARK(wjr_bitset_intersection<256, false>);
BENCHMARK(wjr_bitset_intersection<256, true>);
BENCHMARK(wjr_bitset_intersection<65536, false>);
BENCHMARK(wjr_bitset_intersection<65536, true>);
BENCHMARK(wjr_bitset_format<130, false>);
BENCHMARK(wjr_bitset_format<130, true>);
BENCHMARK(wjr_bitset_format<4096, false>);
BENCHMARK(wjr_bitset_format<4096, true>);

} // namespace
