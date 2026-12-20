#include "nexus60.hpp"
#include "nexus58.hpp"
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
    std::puts("mode,n,K,std_med,v58_med,v60_med,v60_p95,v60_max,v60_vs_std,v60_vs_v58");
    const U n = 1000000;

    for (const char* mode : {"uniform", "phase", "half_zero", "hot100", "hot200", "hot400", "hot800", "hot1200", "full_u32"}) {
        bool bounded = (std::string(mode) != "full_u32");
        U K = bounded ? 50176u : 0u;
        std::vector<double> t_std, t_v58, t_v60;

        for (U seed = 1101; seed <= 1107; ++seed) {
            std::mt19937 gen(seed);
            std::vector<U> a(n);
            for (U i = 0; i < n; ++i) {
                U r = gen();
                if (!bounded) a[i] = r;
                else if (mode[0] == 'u') a[i] = r % 50176;
                else if (mode[0] == 'p') a[i] = r % (i < 500000 ? 256 : 50176);
                else if (mode[1] == 'a') a[i] = (r & 1) ? 0 : gen() % 50176;
                else a[i] = (r & 1) ? ((gen() % U(std::atoi(mode + 3))) * 109 % 3136) * 16 + gen() % 16 : gen() % 50176;
            }
            auto ref = a;
            std::sort(ref.begin(), ref.end());

            for (int rep = 0; rep < 3; ++rep) {
                {
                    auto b = a;
                    auto st = std::chrono::steady_clock::now();
                    std::sort(b.begin(), b.end());
                    t_std.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - st).count());
                    if (b != ref) std::abort();
                }
                if (bounded) {
                    auto b = a;
                    auto st = std::chrono::steady_clock::now();
                    long w = nexus58::sort(b.data(), n, K);
                    t_v58.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - st).count());
                    if (w < 0 || b != ref) std::abort();
                }
                {
                    auto b = a;
                    auto st = std::chrono::steady_clock::now();
                    nexus60::sort(b.data(), n);
                    t_v60.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - st).count());
                    if (b != ref) std::abort();
                }
            }
        }

        double m_std = median_of(t_std);
        std::sort(t_v60.begin(), t_v60.end());
        double m_v60 = t_v60[t_v60.size() / 2];
        double p95_v60 = t_v60[19];
        double max_v60 = t_v60.back();
        if (bounded) {
            double m_v58 = median_of(t_v58);
            std::printf("%s,%u,%u,%.3f,%.3f,%.3f,%.3f,%.3f,%.2fx,%.2fx\n",
                        mode, n, K, m_std, m_v58, m_v60, p95_v60, max_v60, m_std / m_v60, m_v58 / m_v60);
        } else {
            std::printf("%s,%u,2^32,%.3f,N/A,%.3f,%.3f,%.3f,%.2fx,N/A\n",
                        mode, n, m_std, m_v60, p95_v60, max_v60, m_std / m_v60);
        }
    }

    // 64-bit uniform benchmark
    std::vector<double> t_std64, t_v60_64;
    for (U seed = 1101; seed <= 1107; ++seed) {
        std::mt19937_64 gen(seed);
        std::vector<U64> a(n);
        for (auto& x : a) x = gen();
        auto ref = a;
        std::sort(ref.begin(), ref.end());
        for (int rep = 0; rep < 3; ++rep) {
            {
                auto b = a;
                auto st = std::chrono::steady_clock::now();
                std::sort(b.begin(), b.end());
                t_std64.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - st).count());
                if (b != ref) std::abort();
            }
            {
                auto b = a;
                auto st = std::chrono::steady_clock::now();
                nexus60::sort(b.data(), n);
                t_v60_64.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - st).count());
                if (b != ref) std::abort();
            }
        }
    }
    std::sort(t_v60_64.begin(), t_v60_64.end());
    double m_std64 = median_of(t_std64);
    double m_v60_64 = t_v60_64[t_v60_64.size() / 2];
    std::printf("full_u64,%u,2^64,%.3f,N/A,%.3f,%.3f,%.3f,%.2fx,N/A\n",
                n, m_std64, m_v60_64, t_v60_64[19], t_v60_64.back(), m_std64 / m_v60_64);
    return 0;
}
