#include <numeric>
#include <span>
#include <vector>

#include <benchmark/benchmark.h>

#include <wjr/ring_buffer.hpp>

namespace {
// An odd capacity moves the split point on every cycle. Neither path grows.
template <bool Bulk>
void wjr_ring_buffer_cycle(benchmark::State &state) {
    const auto n = static_cast<size_t>(state.range(0));
    std::vector<uint32_t> input(n);
    std::iota(input.begin(), input.end(), 1u);
    const std::span<const uint32_t> batch(input.data(), n);
    wjr::ring_buffer<uint32_t> queue(2 * n + 1, wjr::in_place_reserve);
    for (auto _ : state) {
        if constexpr (Bulk) {
            queue.append_range(batch);
        } else {
            queue.reserve(queue.size() + n);
            for (auto value : batch)
                queue.push_back(value);
        }
        benchmark::DoNotOptimize(queue.data());
        benchmark::ClobberMemory();
        if constexpr (Bulk) {
            queue.consume(n);
        } else {
            for (size_t i = 0; i < n; ++i)
                queue.pop_front();
        }
    }
    state.SetItemsProcessed(state.iterations() * state.range(0));
}

BENCHMARK(wjr_ring_buffer_cycle<false>)->Arg(1)->Arg(2)->Arg(3)->Arg(16)->Arg(64)->Arg(1024);
BENCHMARK(wjr_ring_buffer_cycle<true>)->Arg(1)->Arg(2)->Arg(3)->Arg(16)->Arg(64)->Arg(1024);

} // namespace
