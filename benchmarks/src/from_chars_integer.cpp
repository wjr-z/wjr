#include <charconv>
#include <cstdint>
#include <string>
#include <string_view>

#include <benchmark/benchmark.h>

#include <wjr/format/charconv.hpp>

namespace {

template <unsigned Base, bool Standard>
void wjr_integer_parse(benchmark::State &state) {
    const std::string text(static_cast<std::size_t>(state.range(0)), '1');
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

BENCHMARK(wjr_integer_parse<10, false>)->Arg(1)->Arg(3)->Arg(7)->Arg(8)->Arg(16)->Arg(20)->Arg(32);
BENCHMARK(wjr_integer_parse<10, true>)->Arg(1)->Arg(3)->Arg(7)->Arg(8)->Arg(16)->Arg(20)->Arg(32);
BENCHMARK(wjr_integer_parse<2, false>)->Arg(3)->Arg(8)->Arg(32)->Arg(64);
BENCHMARK(wjr_integer_parse<2, true>)->Arg(3)->Arg(8)->Arg(32)->Arg(64);
BENCHMARK(wjr_integer_parse<16, false>)->Arg(4)->Arg(16);
BENCHMARK(wjr_integer_parse<16, true>)->Arg(4)->Arg(16);

} // namespace
