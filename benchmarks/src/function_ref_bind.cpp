#include <cstdint>

#include <benchmark/benchmark.h>

#include <wjr/functional.hpp>

namespace {

struct accumulator {
    std::uint64_t value = 0;

    std::uint64_t update(std::uint64_t x) noexcept { return value = value * 33 + x; }
};

using callback = wjr::function_ref<std::uint64_t(std::uint64_t) noexcept>;

void run_updates(benchmark::State &state, callback fn) {
    benchmark::DoNotOptimize(fn);
    std::uint64_t x = 1;
    for (auto _ : state) {
        x = fn(x);
        benchmark::DoNotOptimize(x);
    }
}

void wjr_function_ref_lambda(benchmark::State &state) {
    accumulator target;
    auto forward = [&](std::uint64_t x) noexcept { return target.update(x); };
    run_updates(state, forward);
}

void wjr_function_ref_bound(benchmark::State &state) {
    accumulator target;
    run_updates(state, {wjr::nontype<&accumulator::update>, target});
}

BENCHMARK(wjr_function_ref_lambda);
BENCHMARK(wjr_function_ref_bound);

} // namespace
