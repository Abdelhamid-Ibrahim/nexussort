#include "nexus60.hpp"
#include <hwy/contrib/sort/vqsort.h>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

using U = std::uint32_t;
using U64 = std::uint64_t;

static double median_of(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}

int main() {
    std::puts("mode,n,std_ms,vqsort_ms,v60_ms,v60_par_ms,v60_vs_vq,par_vs_vq");
    for (U n : {1000000u, 10000000u}) {
        for (const char* mode : {"uniform", "hot1200", "full_u32"}) {
            bool bounded = (std::string(mode) != "full_u32");
            std::vector<double> t_std, t_vq, t_v60, t_par;

            int seeds = (n == 1000000u) ? 5 : 2;
            for (int s = 0; s < seeds; ++s) {
                std::mt19937 gen(1101 + s);
                std::vector<U> a(n);
                for (U i = 0; i < n; ++i) {
                    U r = gen();
                    if (!bounded) a[i] = r;
                    else if (mode[0] == 'u') a[i] = r % 50176;
                    else a[i] = (r & 1) ? ((gen() % 1200u) * 109 % 3136) * 16 + gen() % 16 : gen() % 50176;
                }
                auto ref = a;
                std::sort(ref.begin(), ref.end());

                for (int rep = 0; rep < 3; ++rep) {
                    {
                        auto b = a;
                        auto st = std::chrono::steady_clock::now();
                        std::sort(b.begin(), b.end());
                        t_std.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - st).count());
                    }
                    {
                        auto b = a;
                        auto st = std::chrono::steady_clock::now();
                        hwy::VQSort(b.data(), n, hwy::SortAscending{});
                        t_vq.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - st).count());
                        if (b != ref) std::abort();
                    }
                    {
                        auto b = a;
                        auto st = std::chrono::steady_clock::now();
                        nexus60::sort(b.data(), n);
                        t_v60.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - st).count());
                        if (b != ref) std::abort();
                    }
                    {
                        auto b = a;
                        auto st = std::chrono::steady_clock::now();
                        nexus60::parallel_sort(b.data(), n);
                        t_par.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - st).count());
                        if (b != ref) std::abort();
                    }
                }
            }

            double m_std = median_of(t_std);
            double m_vq = median_of(t_vq);
            double m_v60 = median_of(t_v60);
            double m_par = median_of(t_par);
            std::printf("%s,%u,%.3f,%.3f,%.3f,%.3f,%.2fx,%.2fx\n",
                        mode, n, m_std, m_vq, m_v60, m_par, m_vq / m_v60, m_vq / m_par);
        }
    }
    return 0;
}
