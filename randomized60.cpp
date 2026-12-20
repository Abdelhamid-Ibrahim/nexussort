#include "nexus60.hpp"
#include "nexus58.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <numeric>
#include <random>
#include <vector>

using U = unsigned;

static double median_of(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}

int main() {
    std::mt19937 rng(5818);
    std::vector<double> ratios[3];
    int wins[3]{};

    for (U c = 0; c < 72; ++c) {
        U n = 250000 + rng() % 750001, R = 1900 + rng() % 1237, K = 16 * R - rng() % 16;
        U H = 1 + rng() % 1300, pct = 25 + rng() % 66;
        std::vector<U> groups(R), a(n);
        std::iota(groups.begin(), groups.end(), 0u);
        std::shuffle(groups.begin(), groups.end(), rng);
        U mode_id = c % 3;
        U block = 32 + rng() % 8192;
        if (mode_id == 1) {
            H = 1 + rng() % 48;
            U first = rng() % (R - H);
            std::iota(groups.begin(), groups.begin() + H, first);
        }
        for (U i = 0; i < n; ++i) {
            bool hot = mode_id == 0 ? rng() % 100 < pct : mode_id == 1 ? i < n * pct / 100 : (i % block) * 100 < block * pct;
            U g = groups[rng() % H];
            a[i] = hot ? g * 16 + rng() % std::min(16u, K - g * 16) : rng() % K;
        }
        auto ref = a;
        std::sort(ref.begin(), ref.end());

        for (U rep = 0; rep < 2; ++rep) {
            double ms[2];
            U first = (c + rep) % 2;
            for (U id : {first, 1 - first}) {
                auto b = a;
                auto start = std::chrono::steady_clock::now();
                if (id == 0) {
                    nexus60::sort(b.data(), n);
                } else {
                    long w = nexus58::sort(b.data(), n, K);
                    if (w < 0) std::abort();
                }
                ms[id] = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
                if (b != ref) std::abort();
            }
            double ratio = ms[1] / ms[0];
            ratios[mode_id].push_back(ratio);
            if (ratio > 1.0) ++wins[mode_id];
        }
    }

    const char* names[3] = {"scattered", "phase", "alternating"};
    std::vector<double> all;
    int total_wins = 0;
    for (int m = 0; m < 3; ++m) {
        all.insert(all.end(), ratios[m].begin(), ratios[m].end());
        total_wins += wins[m];
        std::printf("%s: %zu pairs, %d wins vs V58, %.4fx median paired speedup\n",
                    names[m], ratios[m].size(), wins[m], median_of(ratios[m]));
    }
    std::printf("all: %zu pairs, %d wins vs V58, %.4fx median paired speedup\n",
                all.size(), total_wins, median_of(all));
    return 0;
}
