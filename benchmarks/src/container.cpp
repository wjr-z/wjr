#include "detail.hpp"

#include <array>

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
