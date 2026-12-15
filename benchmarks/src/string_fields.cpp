#include <cstdint>
#include <string>
#include <string_view>

#include <benchmark/benchmark.h>

#include <wjr/string_fields.hpp>

namespace {

enum class scan { scalar, find, view };

template <scan Method>
std::size_t field_checksum(std::string_view text) {
    std::size_t sum = 0;
    auto consume = [&](std::string_view s) {
        sum += (s.size() + 1) * 17 + (s.empty() ? 0 : static_cast<unsigned char>(s.front()));
    };

    if constexpr (Method == scan::view) {
        for (auto field : wjr::split_view(text, ','))
            consume(field);
    } else if constexpr (Method == scan::find) {
        for (;;) {
            const auto pos = text.find(',');
            if (pos == text.npos)
                break;
            consume({text.data(), pos});
            text.remove_prefix(pos + 1);
        }
        consume(text);
    } else {
        auto *first = text.data();
        const auto *last = first + text.size();
        for (auto *p = first; p != last; ++p) {
            if (*p == ',') {
                consume({first, static_cast<std::size_t>(p - first)});
                first = p + 1;
            }
        }
        consume({first, static_cast<std::size_t>(last - first)});
    }
    return sum;
}

template <scan Method>
void wjr_string_fields(benchmark::State &state) {
    std::string input(1024, 'x');
    const auto stride = static_cast<unsigned>(state.range(0));
    std::uint32_t seed = 42;
    if (stride) {
        for (auto &c : input) {
            seed = seed * 1664525u + 1013904223u;
            if ((seed >> 16) % stride == 0)
                c = ',';
        }
    }

    std::string_view view(input);
    for (auto _ : state) {
        benchmark::DoNotOptimize(view);
        auto result = field_checksum<Method>(view);
        benchmark::DoNotOptimize(result);
    }
    state.SetBytesProcessed(state.iterations() * static_cast<std::int64_t>(input.size()));
}

BENCHMARK(wjr_string_fields<scan::scalar>)->Arg(0)->Arg(1)->Arg(4)->Arg(16)->Arg(64)->Arg(256);
BENCHMARK(wjr_string_fields<scan::find>)->Arg(0)->Arg(1)->Arg(4)->Arg(16)->Arg(64)->Arg(256);
BENCHMARK(wjr_string_fields<scan::view>)->Arg(0)->Arg(1)->Arg(4)->Arg(16)->Arg(64)->Arg(256);

} // namespace
