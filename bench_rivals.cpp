#include "nexus60.hpp"
#ifdef HAS_HWY
#include <hwy/contrib/sort/vqsort.h>
#endif
#include "ska_sort.hpp"
#ifdef HAS_IPS4O
#include "ips4o.hpp"
#endif
#include <parlay/primitives.h>
#include <parlay/sequence.h>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <random>
#include <vector>

using U = std::uint32_t;
using U64 = std::uint64_t;

template <class Fn>
double bench_best(const std::vector<U>& a, int reps, Fn fn) {
    double best = 1e9;
    for (int r = 0; r < reps; ++r) {
        auto b = a;
        auto t0 = std::chrono::steady_clock::now();
        fn(b);
        double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        if (!std::is_sorted(b.begin(), b.end())) std::abort();
        if (ms < best) best = ms;
    }
    return best;
}

int main() {
    std::puts("=== Single-Threaded SOTA Rivals (ms, best of 5 for 1M/10M, best of 2 for 100M) ===");
    std::puts("mode,n,std_sort,vqsort,ska_sort,ips4o_seq,nexus60_seq");
    for (U n : {1000000u, 10000000u, 100000000u}) {
        int reps = (n <= 10000000u) ? 5 : 2;
        std::mt19937 rng(1101);
        std::vector<U> a(n);
        for (auto& x : a) x = rng();

        double t_std = bench_best(a, reps, [](auto& v) { std::sort(v.begin(), v.end()); });
#ifdef HAS_HWY
        double t_vq  = bench_best(a, reps, [](auto& v) { hwy::VQSort(v.data(), v.size(), hwy::SortAscending{}); });
#else
        double t_vq  = 0.0;
#endif
        double t_ska = bench_best(a, reps, [](auto& v) { ska_sort(v.begin(), v.end()); });
#ifdef HAS_IPS4O
        double t_ips = bench_best(a, reps, [](auto& v) { ips4o::sort(v.begin(), v.end()); });
#else
        double t_ips = 0.0;
#endif
        double t_n60 = bench_best(a, reps, [](auto& v) { nexus60::sort(v.data(), static_cast<U>(v.size())); });
        std::printf("full_u32,%u,%.2f,%.2f,%.2f,%.2f,%.2f\n", n, t_std, t_vq, t_ska, t_ips, t_n60);
    }

    std::puts("\n=== Multi-Threaded SOTA Rivals (ms) ===");
    std::puts("mode,n,ips4o_par,parlay_int_sort,nexus60_par");
    for (U n : {1000000u, 10000000u, 100000000u}) {
        int reps = (n <= 10000000u) ? 5 : 2;
        std::mt19937 rng(1101);
        std::vector<U> a(n);
        for (auto& x : a) x = rng();

#ifdef HAS_IPS4O
        double t_ipsp = bench_best(a, reps, [](auto& v) { ips4o::parallel::sort(v.begin(), v.end()); });
#else
        double t_ipsp = 0.0;
#endif
        double t_parl = 1e9;
        for (int r = 0; r < reps; ++r) {
            parlay::sequence<U> seq(a.begin(), a.end());
            auto t0 = std::chrono::steady_clock::now();
            parlay::integer_sort_inplace(seq);
            double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            if (!std::is_sorted(seq.begin(), seq.end())) std::abort();
            if (ms < t_parl) t_parl = ms;
        }
        double t_n60p = bench_best(a, reps, [](auto& v) { nexus60::parallel_sort(v.data(), static_cast<U>(v.size())); });
        std::printf("full_u32,%u,%.2f,%.2f,%.2f\n", n, t_ipsp, t_parl, t_n60p);
    }
    return 0;
}
