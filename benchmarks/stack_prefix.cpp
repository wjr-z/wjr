#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <wjr/memory/automatic_free_pool.hpp>
#include <wjr/memory/stack_allocator.hpp>
#ifdef _WIN32
    #define NOMINMAX
    #include <windows.h>

    // Requires Windows types.
    #include <psapi.h>
long faults() {
    PROCESS_MEMORY_COUNTERS m{};
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &m, sizeof(m)))
        std::abort();
    return m.PageFaultCount;
}
#else
    #include <sched.h>
    #include <sys/mman.h>
    #include <sys/resource.h>
long faults() {
    rusage m{};
    getrusage(RUSAGE_SELF, &m);
    return m.ru_minflt;
}
#endif
constexpr size_t K = 1024;
thread_local std::byte *mapping;
std::byte *map_prefix(size_t n) {
#ifdef _WIN32
    auto p = VirtualAlloc(nullptr, n, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!p)
        std::abort();
#else
    auto p = mmap(nullptr, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED)
        std::abort();
#endif
    return mapping = static_cast<std::byte *>(p);
}
void reset() {
    auto &a = wjr::mem::_stack_allocator_singleton_object;
    wjr::mem::_get_stack_free_pool().clear();
    if (mapping) {
#ifdef _WIN32
        if (!VirtualFree(mapping, 0, MEM_RELEASE))
            std::abort();
#else
        if (munmap(mapping, PREFIX_K * K))
            std::abort();
#endif
        mapping = nullptr;
    }
    ::new (&a) wjr::stack_allocator_object{};
}
using clock_type = std::chrono::steady_clock;
double now() {
    return std::chrono::duration<double, std::nano>(clock_type::now().time_since_epoch()).count();
}
using owner = wjr::unique_stack_allocator;
void write_byte(void *p) { *static_cast<volatile unsigned char *>(p) = 1; }
void cold(int pages) {
    constexpr int repeats = 200;
    double alloc = 0, touch = 0, cleanup = 0;
    auto before = faults();
    for (int r = 0; r < repeats; r++) {
        void *slots[12];
        double start = now();
        {
            owner a;
            for (int j = 0; j < pages; j++)
                slots[j] = a.allocate(4096);
            double t = now();
            alloc += t - start;
            for (int j = 0; j < pages; j++)
                write_byte(slots[j]);
            double u = now();
            touch += u - t;
            start = u;
        }
        reset();
        cleanup += now() - start;
    }
    printf("cold%d %.2f %.2f %.2f %.3f\n", pages, alloc / repeats, touch / repeats,
           cleanup / repeats, double(faults() - before) / repeats);
}
volatile size_t request;
[[gnu::noinline]] void run(int count, size_t n, int rounds, bool mixed, size_t stride) {
    for (int r = 0; r < rounds; r++) {
        owner a;
        if (mixed)
            write_byte(a.allocate(request));
        for (int j = 0; j < count; j++)
            write_byte(static_cast<unsigned char *>(a.allocate(n)) + j * stride);
    }
}
void bench(const char *name, int count, size_t n, bool mixed = false, size_t stride = 0) {
    constexpr int reps = 30000;
    run(count, n, 500, mixed, stride);
    auto f = faults();
    double t = now();
    run(count, n, reps, mixed, stride);
    double elapsed = now() - t;
    printf("%s %.3f %ld\n", name, elapsed / reps, faults() - f);
    reset();
}
int main() {
#ifdef _WIN32
    SetThreadAffinityMask(GetCurrentThread(), 1);
#else
    cpu_set_t mask;
    CPU_ZERO(&mask);
    if (!sched_getaffinity(0, sizeof mask, &mask)) {
        for (int i = 0; i < CPU_SETSIZE; i++)
            if (CPU_ISSET(i, &mask)) {
                CPU_ZERO(&mask);
                CPU_SET(i, &mask);
                sched_setaffinity(0, sizeof mask, &mask);
                break;
            }
    }
#endif
    request = 24 * K;
    for (int i = 0; i < 3; i++) {
        owner outer;
        auto p = outer.allocate<unsigned char>(1);
        *p = 31;
        {
            owner child;
            for (int j = 0; j < 100; j++)
                write_byte(child.allocate(4096));
        }
        if (*p != 31)
            std::abort();
    }
    reset();
    for (int i = 0; i < 3; i++) {
        cold(1);
        cold(12);
        bench("small", 32, 64);
        bench("first16", 16, K);
        bench("cross40", 40, K);
        bench("fragment", 4, 12 * K);
        bench("cross60", 15, 4 * K);
        bench("cross80", 20, 4 * K);
        bench("mixed", 32, K, true);
        bench("mixed48", 48, K, true);
        bench("mixed40", 40, K, true);
        bench("cross96", 24, 4 * K);
        bench("offset60", 15, 4 * K, false, 64);
        bench("offset80", 20, 4 * K, false, 64);
        bench("offset96", 24, 4 * K, false, 64);
        bench("mixed48offset", 48, K, true, 16);
        bench("offset48", 48, K, false, 16);
    }
}
