#include <charconv>
#include <cstdint>
#include <cstring>
#include <string_view>

#include <benchmark/benchmark.h>

#include <wjr/format/append_integer.hpp>

namespace {

enum class backend { standard, wjr_direct, writer };

template <int Base, backend Backend>
std::size_t write_record(std::span<char> buffer, std::string_view key, std::uint64_t value) {
    if constexpr (Backend == backend::writer) {
        wjr::text_writer out(buffer);
        if (out.try_append(key) && out.try_push_back('=') &&
            wjr::try_append_integer<Base>(out, value) && out.try_push_back('\n'))
            return out.size();
    } else {
        if (key.size() >= buffer.size())
            return 0;
        if (!key.empty())
            std::memmove(buffer.data(), key.data(), key.size());
        auto *first = buffer.data() + key.size();
        *first++ = '=';
        auto *last = buffer.data() + buffer.size();
        if (first == last)
            return 0;
        auto result = [&] {
            if constexpr (Backend == backend::standard)
                return std::to_chars(first, last, value, Base);
            else
                return wjr::to_chars(first, last, value, wjr::integral_constant<unsigned, Base>{});
        }();
        if (result.ec == std::errc{} && result.ptr != last) {
            *result.ptr = '\n';
            return static_cast<std::size_t>(result.ptr - buffer.data()) + 1;
        }
    }
    return 0;
}

template <int Base, backend Backend>
void wjr_text_record(benchmark::State &state) {
    char buffer[96];
    const std::span<char> output(buffer, static_cast<std::size_t>(state.range(0)));
    std::string_view key = "user";
    std::uint64_t value = 12345678;
    for (auto _ : state) {
        value = value * 6364136223846793005ull + 1;
        benchmark::DoNotOptimize(key);
        auto n = write_record<Base, Backend>(output, key, value);
        benchmark::DoNotOptimize(n);
        benchmark::ClobberMemory();
    }
}

BENCHMARK(wjr_text_record<10, backend::standard>)->Arg(96)->Arg(9);
BENCHMARK(wjr_text_record<10, backend::wjr_direct>)->Arg(96)->Arg(9);
BENCHMARK(wjr_text_record<10, backend::writer>)->Arg(96)->Arg(9);
BENCHMARK(wjr_text_record<16, backend::standard>)->Arg(96);
BENCHMARK(wjr_text_record<16, backend::wjr_direct>)->Arg(96);
BENCHMARK(wjr_text_record<16, backend::writer>)->Arg(96);
BENCHMARK(wjr_text_record<2, backend::standard>)->Arg(96);
BENCHMARK(wjr_text_record<2, backend::wjr_direct>)->Arg(96);
BENCHMARK(wjr_text_record<2, backend::writer>)->Arg(96);

} // namespace
