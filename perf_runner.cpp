#include "nexus58.hpp"
#include "nexus60.hpp"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "Usage: %s <v58|v60|std> <uniform|hot1200|full_u32> [iters=20]\n", argv[0]);
        return 1;
    }
    const char* algo = argv[1];
    const char* mode = argv[2];
    int iters = argc > 3 ? std::atoi(argv[3]) : 20;
    const std::uint32_t n = 1000000;
    const std::uint32_t K = 50176;

    std::mt19937 gen(1101);
    std::vector<std::uint32_t> base(n);
    for (std::uint32_t i = 0; i < n; ++i) {
        std::uint32_t r = gen();
        if (std::strcmp(mode, "full_u32") == 0) base[i] = r;
        else if (std::strcmp(mode, "uniform") == 0) base[i] = r % K;
        else base[i] = (r & 1) ? ((gen() % 1200u) * 109 % 3136) * 16 + gen() % 16 : gen() % K;
    }

    std::vector<std::uint32_t> buf(n);
    volatile std::uint32_t sink = 0;
    for (int it = 0; it < iters; ++it) {
        std::memcpy(buf.data(), base.data(), n * sizeof(std::uint32_t));
        if (std::strcmp(algo, "v58") == 0) {
            if (nexus58::sort(buf.data(), n, K) < 0) return 2;
        } else if (std::strcmp(algo, "v60") == 0) {
            nexus60::sort(buf.data(), n);
        } else {
            std::sort(buf.begin(), buf.end());
        }
        sink ^= buf[0] ^ buf[n - 1];
    }
    return 0;
}
