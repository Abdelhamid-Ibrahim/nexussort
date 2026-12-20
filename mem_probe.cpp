#include "nexus58.hpp"
#include "nexus60.hpp"
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <random>
#include <vector>

// Count any C++ heap allocations during the measured sort call.
static std::atomic<std::size_t> g_alloc_count{0};
static std::atomic<std::size_t> g_alloc_bytes{0};
static thread_local bool g_tracking = false;

void* operator new(std::size_t sz) {
    if (g_tracking) {
        g_alloc_count.fetch_add(1, std::memory_order_relaxed);
        g_alloc_bytes.fetch_add(sz, std::memory_order_relaxed);
    }
    void* p = std::malloc(sz ? sz : 1);
    if (!p) throw std::bad_alloc();
    return p;
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

static constexpr std::size_t PROBE_BYTES = 96 * 1024;

__attribute__((noinline)) void paint_stack(std::uintptr_t* base_addr) {
    volatile std::uint8_t buf[PROBE_BYTES];
    for (std::size_t i = 0; i < PROBE_BYTES; ++i) buf[i] = 0xA5;
    *base_addr = reinterpret_cast<std::uintptr_t>(const_cast<std::uint8_t*>(buf));
}

__attribute__((noinline)) std::size_t measure_stack(std::uintptr_t base_addr) {
    volatile std::uint8_t buf[PROBE_BYTES];
    // Scan from lowest address upward (stack grows downward on x86-64/arm64).
    const std::uint8_t* p = reinterpret_cast<const std::uint8_t*>(base_addr);
    std::size_t untouched = 0;
    while (untouched < PROBE_BYTES && p[untouched] == 0xA5) {
        ++untouched;
    }
    (void)buf;
    return PROBE_BYTES - untouched;
}

__attribute__((noinline)) long call_v58(std::uint32_t* a, std::uint32_t n, std::uint32_t K) {
    return nexus58::sort(a, n, K);
}

__attribute__((noinline)) void call_v60_u32(std::uint32_t* a, std::uint32_t n) {
    nexus60::sort(a, n);
}

__attribute__((noinline)) void call_v60_u64(std::uint64_t* a, std::uint32_t n) {
    nexus60::sort(a, n);
}

int main() {
    std::mt19937 rng(6000);
    std::mt19937_64 rng64(6000);
    const std::uint32_t n = 1000000;

    std::vector<std::uint32_t> orig32(n);
    for (auto& x : orig32) x = rng() % 50176;
    std::vector<std::uint32_t> full32(n);
    for (auto& x : full32) x = rng();
    std::vector<std::uint64_t> full64(n);
    for (auto& x : full64) x = rng64();

    std::uintptr_t base = 0;

    // 1. V58
    {
        auto a = orig32;
        g_alloc_count = 0; g_alloc_bytes = 0;
        paint_stack(&base);
        g_tracking = true;
        long w = call_v58(a.data(), n, 50176);
        g_tracking = false;
        std::size_t stack_used = measure_stack(base);
        std::printf("nexus58 (n=1M, K=50176): stack_hwm=%zu bytes, heap_allocs=%zu, heap_bytes=%zu, writes=%ld\n",
                    stack_used, g_alloc_count.load(), g_alloc_bytes.load(), w);
    }

    // 2. V60 u32
    {
        auto a = full32;
        g_alloc_count = 0; g_alloc_bytes = 0;
        paint_stack(&base);
        g_tracking = true;
        call_v60_u32(a.data(), n);
        g_tracking = false;
        std::size_t stack_used = measure_stack(base);
        std::printf("nexus60 u32 (n=1M, 2^32): stack_hwm=%zu bytes, heap_allocs=%zu, heap_bytes=%zu\n",
                    stack_used, g_alloc_count.load(), g_alloc_bytes.load());
    }

    // 3. V60 u64
    {
        auto a = full64;
        g_alloc_count = 0; g_alloc_bytes = 0;
        paint_stack(&base);
        g_tracking = true;
        call_v60_u64(a.data(), n);
        g_tracking = false;
        std::size_t stack_used = measure_stack(base);
        std::printf("nexus60 u64 (n=1M, 2^64): stack_hwm=%zu bytes, heap_allocs=%zu, heap_bytes=%zu\n",
                    stack_used, g_alloc_count.load(), g_alloc_bytes.load());
    }

    return 0;
}
