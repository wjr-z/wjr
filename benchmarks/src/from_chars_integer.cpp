#include <charconv>
#include <cstdint>
#include <string>
#include <string_view>

#include <benchmark/benchmark.h>

#include <wjr/format/charconv.hpp>

namespace {

template <unsigned Base, bool Standard, char Digit = '1'>
void wjr_integer_parse(benchmark::State &state) {
    const std::string text(static_cast<std::size_t>(state.range(0)), Digit);
    std::string_view input(text);
    for (auto _ : state) {
        benchmark::DoNotOptimize(input);
        std::uint64_t value = 0;
        const auto *first = input.data();
        const auto *last = first + input.size();
        auto result = [&] {
            if constexpr (Standard)
                return std::from_chars(first, last, value, Base);
            else
                return wjr::from_chars(first, last, value,
                                       wjr::integral_constant<unsigned, Base>{});
        }();
        benchmark::DoNotOptimize(value);
        benchmark::DoNotOptimize(result);
    }
}

void decimal_lengths(benchmark::internal::Benchmark *benchmark) {
    for (int length : {1, 3, 7, 8, 16, 20, 32, 64})
        benchmark->Arg(length);
}

BENCHMARK(wjr_integer_parse<10, false>)->Apply(decimal_lengths);
BENCHMARK(wjr_integer_parse<10, true>)->Apply(decimal_lengths);
BENCHMARK(wjr_integer_parse<10, false, '0'>)->Arg(4)->Arg(9)->Arg(20)->Arg(64);
BENCHMARK(wjr_integer_parse<10, true, '0'>)->Arg(4)->Arg(9)->Arg(20)->Arg(64);
BENCHMARK(wjr_integer_parse<2, false>)->Arg(3)->Arg(8)->Arg(32)->Arg(64);
BENCHMARK(wjr_integer_parse<2, true>)->Arg(3)->Arg(8)->Arg(32)->Arg(64);
BENCHMARK(wjr_integer_parse<16, false>)->Arg(4)->Arg(16);
BENCHMARK(wjr_integer_parse<16, true>)->Arg(4)->Arg(16);

} // namespace
