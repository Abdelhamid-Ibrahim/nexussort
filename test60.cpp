#include "nexus60.hpp"
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <numeric>
#include <random>
#include <string>
#include <string_view>
#include <vector>

using U = std::uint32_t;

void verify_sort(std::vector<U> a) {
    auto ref = a;
    std::sort(ref.begin(), ref.end());
    nexus60::sort(a.data(), static_cast<U>(a.size()));
    if (a != ref) {
        std::fprintf(stderr, "Mismatch on n=%zu\n", a.size());
        std::abort();
    }
}

void verify_bounded(std::vector<U> a, U K, bool expect_ok) {
    auto ref = a;
    auto orig = a;
    std::sort(ref.begin(), ref.end());
    long res = nexus60::sort(a.data(), static_cast<U>(a.size()), K);
    if (expect_ok) {
        if (res != 0 || a != ref) {
            std::fprintf(stderr, "Bounded mismatch on n=%zu K=%u\n", a.size(), K);
            std::abort();
        }
    } else {
        if (res != -1 || a != orig) {
            std::fprintf(stderr, "Bounded reject failure on n=%zu K=%u\n", a.size(), K);
            std::abort();
        }
    }
}

int main() {
    std::mt19937 rng(6060);

    // 1. Edge sizes: 0..64, around SCRATCH_CAP (8192), and larger.
    for (U n = 0; n <= 64; ++n) {
        std::vector<U> a(n);
        for (U trial = 0; trial < 10; ++trial) {
            for (auto& x : a) x = rng();
            verify_sort(a);
        }
        std::iota(a.begin(), a.end(), 0u);
        verify_sort(a);
        std::reverse(a.begin(), a.end());
        verify_sort(a);
    }

    for (U n : {8191u, 8192u, 8193u, 16384u, 65536u, 100000u}) {
        std::vector<U> a(n);
        // Full 32-bit uniform
        for (auto& x : a) x = rng();
        verify_sort(a);

        // Already sorted & reversed
        std::sort(a.begin(), a.end());
        verify_sort(a);
        std::reverse(a.begin(), a.end());
        verify_sort(a);

        // All equal
        std::fill(a.begin(), a.end(), 0xDEADBEEFu);
        verify_sort(a);

        // Single-byte difference at each byte position
        for (int s = 0; s < 32; s += 8) {
            for (auto& x : a) x = 0x12345678u ^ ((rng() & 255u) << s);
            verify_sort(a);
        }

        // Skewed / heavy duplicates
        for (U i = 0; i < n; ++i) a[i] = (i & 1) ? 0u : rng();
        verify_sort(a);
    }

    // 2. Differential random tests across varied sizes and key ranges.
    for (int t = 0; t < 200; ++t) {
        U n = rng() % 50000;
        std::vector<U> a(n);
        U mask = (t % 4 == 0) ? 0xFFFFFFFFu : (t % 4 == 1) ? 0xFFFFu : (t % 4 == 2) ? 0xFFu : 0xFF00FF00u;
        for (auto& x : a) x = rng() & mask;
        verify_sort(a);
    }

    // 3. Bounded-key validation tests.
    verify_bounded({3, 1, 2}, 4, true);
    verify_bounded({3, 1, 4}, 4, false);
    verify_bounded({0}, 0, false);
    verify_bounded({}, 1, true);
    verify_bounded({}, 0, false);

    // 4. 64-bit differential and edge-case tests (SCRATCH_CAP = 4096).
    std::mt19937_64 rng64(6064);
    for (U n : {0u, 1u, 32u, 33u, 4095u, 4096u, 4097u, 20000u}) {
        std::vector<std::uint64_t> a64(n);
        for (auto& x : a64) x = rng64();
        auto ref64 = a64;
        std::sort(ref64.begin(), ref64.end());
        nexus60::sort(a64.data(), n);
        if (a64 != ref64) std::abort();

        for (int s = 0; s < 64; s += 8) {
            for (auto& x : a64) x = 0x0123456789ABCDEFULL ^ (std::uint64_t(rng64() & 255u) << s);
            ref64 = a64;
            std::sort(ref64.begin(), ref64.end());
            nexus60::sort(a64.data(), n);
            if (a64 != ref64) std::abort();
        }
    }

    // 5. Signed int32_t, int64_t, float, and double tests.
    for (U n : {0u, 1u, 33u, 4096u, 20000u}) {
        std::vector<std::int32_t> i32(n);
        for (auto& x : i32) x = static_cast<std::int32_t>(rng());
        if (n >= 2) { i32[0] = INT32_MIN; i32[1] = INT32_MAX; }
        auto ref_i32 = i32;
        std::sort(ref_i32.begin(), ref_i32.end());
        nexus60::sort(i32.data(), n);
        if (i32 != ref_i32) std::abort();

        std::vector<std::int64_t> i64(n);
        for (auto& x : i64) x = static_cast<std::int64_t>(rng64());
        if (n >= 2) { i64[0] = INT64_MIN; i64[1] = INT64_MAX; }
        auto ref_i64 = i64;
        std::sort(ref_i64.begin(), ref_i64.end());
        nexus60::sort(i64.data(), n);
        if (i64 != ref_i64) std::abort();

        std::vector<float> f32(n);
        std::uniform_real_distribution<float> df(-1e6f, 1e6f);
        for (auto& x : f32) x = df(rng);
        if (n >= 4) { f32[0] = -INFINITY; f32[1] = INFINITY; f32[2] = -0.0f; f32[3] = 0.0f; }
        auto ref_f32 = f32;
        std::sort(ref_f32.begin(), ref_f32.end());
        nexus60::sort(f32.data(), n);
        if (f32 != ref_f32) std::abort();

        std::vector<double> f64(n);
        std::uniform_real_distribution<double> dd(-1e12, 1e12);
        for (auto& x : f64) x = dd(rng64);
        if (n >= 4) { f64[0] = -INFINITY; f64[1] = INFINITY; f64[2] = -0.0; f64[3] = 0.0; }
        auto ref_f64 = f64;
        std::sort(ref_f64.begin(), ref_f64.end());
        nexus60::sort(f64.data(), n);
        if (f64 != ref_f64) std::abort();
    }

    // 6. Multi-threaded parallel_sort tests (32-bit & 64-bit).
    for (U n : {0u, 100u, 65535u, 65536u, 200000u}) {
        std::vector<U> p32(n);
        for (auto& x : p32) x = rng();
        auto ref32 = p32;
        std::sort(ref32.begin(), ref32.end());
        nexus60::parallel_sort(p32.data(), n);
        if (p32 != ref32) std::abort();

        std::vector<std::uint64_t> p64(n);
        for (auto& x : p64) x = rng64();
        auto ref64 = p64;
        std::sort(ref64.begin(), ref64.end());
        nexus60::parallel_sort(p64.data(), n);
        if (p64 != ref64) std::abort();
    }

    // 7. String, string_view, iterator-range, and custom struct/comparator tests.
    for (U n : {0u, 1u, 32u, 33u, 500u, 5000u}) {
        std::vector<std::string> vs(n);
        for (U i = 0; i < n; ++i) {
            U len = rng() % 40;
            if (i % 7 == 0) vs[i] = "";
            else if (i % 5 == 0) vs[i] = std::string(20, 'a') + std::to_string(rng() % 1000);
            else {
                vs[i].resize(len);
                for (U j = 0; j < len; ++j) vs[i][j] = static_cast<char>('a' + (rng() % 26));
            }
        }
        auto ref_s = vs;
        std::sort(ref_s.begin(), ref_s.end());
        nexus60::sort(vs.begin(), vs.end());
        if (vs != ref_s) std::abort();

        // string_view test
        std::vector<std::string_view> vsv(vs.begin(), vs.end());
        std::shuffle(vsv.begin(), vsv.end(), rng);
        nexus60::sort(vsv.begin(), vsv.end());
        if (std::vector<std::string>(vsv.begin(), vsv.end()) != ref_s) std::abort();
    }

    // Iterator-range numeric & custom struct/comparator fallback
    {
        std::vector<int> vi(1000);
        for (auto& x : vi) x = static_cast<int>(rng());
        auto ref_vi = vi;
        std::sort(ref_vi.begin(), ref_vi.end(), std::greater<int>{});
        nexus60::sort(vi.begin(), vi.end(), std::greater<int>{});
        if (vi != ref_vi) std::abort();

        struct Item { int k, v; bool operator<(const Item& o) const { return k < o.k; } };
        std::vector<Item> items(200);
        for (U i = 0; i < 200; ++i) items[i] = {static_cast<int>(rng() % 50), static_cast<int>(i)};
        auto ref_it = items;
        std::sort(ref_it.begin(), ref_it.end());
        nexus60::sort(items.begin(), items.end());
        for (U i = 0; i < 200; ++i) if (items[i].k != ref_it[i].k) std::abort();
    }

    // 8. Unrestricted linear-time exact_write_sort tests (verifying w == d for full 2^32 keys).
    for (U n : {0u, 1u, 2u, 33u, 1000u, 20000u}) {
        for (int kind = 0; kind < 3; ++kind) {
            std::vector<U> ew(n);
            for (U i = 0; i < n; ++i) {
                ew[i] = (kind == 0) ? rng() : (kind == 1) ? (rng() % 5) : (n - i);
            }
            auto ref_ew = ew;
            std::sort(ref_ew.begin(), ref_ew.end());
            long d = 0;
            for (U i = 0; i < n; ++i) d += (ew[i] != ref_ew[i]);
            long w = nexus60::exact_write_sort(ew.data(), n);
            if (ew != ref_ew || w != d) {
                std::fprintf(stderr, "exact_write_sort mismatch n=%u kind=%d w=%ld d=%ld\n", n, kind, w, d);
                std::abort();
            }
        }
    }

    // 9. NaN handling (float/double) + sort_by struct projection + randomized property fuzzing.
    {
        std::vector<float> fnans = {3.0f, NAN, -1.5f, -NAN, 0.0f, -0.0f, 2.0f};
        nexus60::sort(fnans.begin(), fnans.end());
        if (!std::isnan(fnans[5]) || !std::isnan(fnans[6])) std::abort();
        if (!std::is_sorted(fnans.begin(), fnans.begin() + 5)) std::abort();

        std::vector<double> dnans(500);
        for (U i = 0; i < 500; ++i) dnans[i] = (i % 13 == 0) ? NAN : (static_cast<double>(rng()) - 2e9);
        nexus60::sort(dnans.begin(), dnans.end());
        U non_nan = 0;
        while (non_nan < 500 && !std::isnan(dnans[non_nan])) ++non_nan;
        if (!std::is_sorted(dnans.begin(), dnans.begin() + non_nan)) std::abort();
        for (U i = non_nan; i < 500; ++i) if (!std::isnan(dnans[i])) std::abort();

        struct Record { std::uint64_t id; double price; std::string name; };
        std::vector<Record> recs(5000);
        for (U i = 0; i < 5000; ++i) {
            recs[i] = {rng() % 100000, (i % 29 == 0) ? NAN : static_cast<double>(static_cast<int>(rng())) * 0.01, "R" + std::to_string(i)};
        }
        nexus60::sort_by(recs.begin(), recs.end(), [](const Record& r) { return r.id; });
        for (U i = 1; i < 5000; ++i) if (recs[i].id < recs[i - 1].id) std::abort();

        nexus60::sort_by(recs.begin(), recs.end(), [](const Record& r) { return r.price; });
        U rp = 0;
        while (rp < 5000 && !std::isnan(recs[rp].price)) ++rp;
        for (U i = 1; i < rp; ++i) if (recs[i].price < recs[i - 1].price) std::abort();
        for (U i = rp; i < 5000; ++i) if (!std::isnan(recs[i].price)) std::abort();
    }

    // Randomized property fuzzing (500 mixed cases)
    for (int f = 0; f < 500; ++f) {
        U n = rng() % 4096;
        std::vector<U> v(n);
        for (auto& x : v) x = rng();
        verify_sort(v);
    }

    // 10. Zero-heap, <34 KiB stack sparse_exact_sort tests (arbitrary 2^32 keys, <= 1024 distinct).
    {
        std::vector<U> vocab(1024);
        for (auto& x : vocab) x = rng();
        std::vector<U> sp(50000);
        for (U i = 0; i < 50000; ++i) sp[i] = vocab[rng() % 1024];
        auto ref_sp = sp;
        std::sort(ref_sp.begin(), ref_sp.end());
        long d = 0;
        for (U i = 0; i < 50000; ++i) d += (sp[i] != ref_sp[i]);
        long w = nexus60::sparse_exact_sort(sp.data(), 50000);
        if (sp != ref_sp || w != d) std::abort();

        // > 1024 distinct keys must return -1 without modifying input.
        std::vector<U> too_many(1025);
        std::iota(too_many.begin(), too_many.end(), 1000000u);
        auto orig_tm = too_many;
        if (nexus60::sparse_exact_sort(too_many.data(), 1025) != -1 || too_many != orig_tm) std::abort();
    }

    std::puts("nexus60: all 6-type, string, exact-write, sparse-exact, NaN, struct-projection, and fuzz tests passed!");
    return 0;
}
