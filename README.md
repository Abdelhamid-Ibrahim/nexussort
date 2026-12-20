# NexusSort

[![CI](https://github.com/Abdelhamid-Ibrahim/nexussort/actions/workflows/ci.yml/badge.svg)](https://github.com/Abdelhamid-Ibrahim/nexussort/actions/workflows/ci.yml)
[![Version](https://img.shields.io/badge/release-v1.0.0-blue.svg)](https://github.com/Abdelhamid-Ibrahim/nexussort/releases/tag/v1.0.0)
[![License: MIT](https://img.shields.io/badge/License-MIT-green.svg)](LICENSE)
[![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C.svg)](nexus60.hpp)
[![Rust](https://img.shields.io/badge/Rust-2021-orange.svg)](nexus60.rs)

**NexusSort** is a zero-heap-allocation, `< 64 KiB` stack-bounded family of in-place integer, floating-point, string, and struct-projection sorting algorithms, paired with a multi-threaded cache-line-buffered parallel sorter (`1.56 billion keys/sec` on `100M` `uint32_t` keys on Apple Silicon `arm64`) and a specialized exact-minimal-write ($w = d$) engine for write-constrained systems.

![NexusSort Architecture](docs/architecture.svg)

---

## How It Works

1. **Zero-Heap Radix (`nexus60::sort`)**:
   - **Pre-scan & `NaN` Partition**: Partitions floating-point `NaN`s to the tail and computes a bit-difference mask `diff` to skip constant bytes and already-sorted inputs.
   - **8/11-Bit MSD + 32-Way Prefetch Queue**: Partitions large arrays (`n > SCRATCH_CAP`) in-place using a 4-lane unrolled histogram and a 32-entry strided hole-queue that hides DRAM latency.
   - **32 KiB L1-Resident LSD + Small Network**: Subarrays with `n <= 8192` (`u32`) or `<= 4096` (`u64`) switch to sequential L1-resident counting passes; `n <= 32` finishes with branchless `cswap` networks and insertion sort.
2. **Parallel Cache-Line Scatter (`nexus60::parallel_sort`)**:
   - Threads compute local 1 KiB histograms over disjoint slices, scatter into `tmp` using **64-byte L1 cache-line buffers** (`16` `u32`s / `8` `u64`s per bucket), and work-steal sub-buckets with zero-copy `tmp -> a` scatter.
3. **Exact Minimal-Write (`nexus58::sort` & `sparse_exact_sort`)**:
   - Fits both region directories and packed key cursors inside `< 64 KiB` stack via 9 adaptive layouts, **reverse in-place byte-staging expansion**, and a **3-byte residual-predicted directory** (`[-2048, 2047]`), guaranteeing $w = d$ array writes.

---

## Highlights

- **Single-threaded zero-heap (`nexus60::sort`)**: `0` heap bytes, `~38–56 KiB` stack, **2.5×–5.9× faster** than `std::sort`, **2.5×–4.1× faster** than `ska_sort`, and **2.9×–3.3× faster** than Google `hwy::VQSort` on `arm64`.
- **Multi-threaded (`nexus60::parallel_sort`)**: Parallel local histograms + 64-byte cache-line-buffered scatter + zero-copy sub-bucket scatter: **`64.12 ms`** on `100M` `uint32_t` keys (**25.84×** vs `std::sort`, **19.05×** vs `hwy::VQSort`, **1.54×** vs `parlay::integer_sort`).
- **Exact minimal writes ($w = d$)**:
  - `nexus58::sort(a, n, K)`: `< 64 KiB` stack (`65,228 B` HWM), `0` heap, exact $w = d$ writes for $K \le 65{,}536$.
  - `nexus60::sparse_exact_sort(a, n)`: `~32.3 KiB` stack, `0` heap, exact $w = d$ writes for arbitrary $2^{32}$ keys ($\le 1{,}024$ distinct).
  - `nexus60::exact_write_sort(a, n)`: $O(b \cdot n)$ linear-time exact $w = d$ writes for unrestricted $2^{32}$ keys ($O(n)$ index pairs).
- **Broad type & language support**: `uint32_t`, `uint64_t`, `int32_t`, `int64_t`, `float`, `double` (with `NaN` partitioning), `std::string`, `std::string_view`, arbitrary struct projections (`sort_by`), native Rust (`nexus60.rs`), and an `extern "C"` FFI library (`nexus60_c.h` / `nexus60_c.cpp`) for Python, Ruby, Deno, Go, Swift, and Java.

---

## Quick Start

### C++17 (Header-Only)
```cpp
#include "nexus60.hpp"
#include <vector>

int main() {
    std::vector<uint32_t> a = {42, 7, 99, 1, 15};
    nexus60::sort(a.begin(), a.end());          // zero-heap, <64 KiB stack
    nexus60::parallel_sort(a.data(), a.size()); // multi-threaded
}
```

Sort structs by any numeric field:
```cpp
struct Record { uint64_t id; double price; };
std::vector<Record> recs = ...;
nexus60::sort_by(recs.begin(), recs.end(), [](const Record& r) { return r.price; });
```

### CMake
```cmake
add_subdirectory(nexussort)
target_link_libraries(your_target PRIVATE nexus60)
```

### Rust
```bash
rustc --test -O nexus60.rs -o nexus60_test && ./nexus60_test
# or via Cargo (Cargo.toml included)
cargo test --release
```

### C ABI / FFI (`libnexus60`)
```bash
g++ -std=c++17 -O3 -DNDEBUG -shared -fPIC nexus60_c.cpp -o libnexus60.so   # Linux
g++ -std=c++17 -O3 -DNDEBUG -shared -fPIC nexus60_c.cpp -o libnexus60.dylib # macOS
```
See `nexus60_c.h` for `nexus60_sort_u32`, `nexus60_parallel_sort_u32`, `nexus60_exact_write_u32`, `nexus60_sparse_exact_u32`, and 64-bit / signed / float variants.

---

## Benchmarks (`arm64`)

![100M Benchmark Comparison](docs/benchmarks.svg)

### 1. SOTA CPU Rivals (`full_u32`, best ms)

**macOS `arm64` (Apple Clang `-O3 -DNDEBUG`):**
| Sorter | Mode | 1M | 10M | 100M |
|---|---|---:|---:|---:|
| `std::sort` | Seq | 15.22 | 154.24 | 1656.99 |
| `hwy::VQSort` | Seq | 8.60 | 101.66 | 1188.11 |
| `ska_sort` | Seq | 8.61 | 130.25 | 999.51 |
| **`nexus60::sort`** | Seq | **2.90** | **32.23** | **393.62** |
| `parlay::integer_sort` | Par | **0.92** | **7.63** | 98.83 |
| **`nexus60::parallel_sort`** | Par | 1.06 | 7.88 | **64.12** |

**OrbStack Linux `arm64` (`g++ 13.3 -O3 -DNDEBUG`):**
| Sorter | Mode | 1M | 10M | 100M |
|---|---|---:|---:|---:|
| `std::sort` | Seq | 38.58 | 450.59 | 5450.03 |
| `ips4o::sort` | Seq | 12.24 | 130.97 | 1404.54 |
| `ska_sort` | Seq | 9.78 | 135.96 | 1042.30 |
| **`nexus60::sort`** | Seq | **5.37** | **44.54** | **745.84** |
| `ips4o::parallel::sort` | Par | 7.63 | 31.41 | 247.54 |
| `parlay::integer_sort` | Par | 2.92 | 30.00 | **131.72** |
| **`nexus60::parallel_sort`** | Par | **1.40** | **15.08** | 136.91 |

### 2. Ten-Language Comparison (`1M` random 32-bit keys)

![Ten-Language Speedup](docs/lang_speedup.svg)

- **Native compiled/JIT** (`langs/`): C++ **4.90×**, Rust **2.63×**, Java 17 **4.90×**, Go 1.22 **5.95×**, Swift **3.22×**, Node.js **1.25×**, Deno **1.21×** vs each language's own stdlib sort.
- **Via C-FFI (`libnexus60`)**: Python 3 (`ctypes`) **203.1×** (`0.912 ms` vs `185.294 ms`), Ruby (`Fiddle`) **29.5×** (`2.675 ms` vs `78.826 ms`), Deno (`Deno.dlopen`) **9.7×** (`1.395 ms` vs `13.535 ms`).

---

## Complexity & Memory

| Variant | Time | Auxiliary Space | Writes |
|---|---|---|---|
| `nexus58::sort(a, n, K)` ($K \le 65{,}536$) | $\Theta(n + K)$ | $O(1)$ (`65,228 B` HWM, `0` heap) | Exact $w = d$ |
| `nexus60::sort(a, n)` | $O(b \cdot n)$ ($\approx O(n)$) | $O(1)$ (`~38–56 KiB` stack, `0` heap) | Non-minimal |
| `nexus60::parallel_sort(a, n)` | $O(n / P)$ | $O(n)$ (`tmp` + $P$ threads) | Non-minimal |
| `nexus60::sparse_exact_sort(a, n)` ($D \le 1{,}024$) | $O(n + D \log D)$ | $O(1)$ (`~32.3 KiB` stack, `0` heap) | Exact $w = d$ |
| `nexus60::exact_write_sort(a, n)` | $O(b \cdot n)$ | $O(n)$ (`8n` bytes) | Exact $w = d$ |

---

## Reproducibility & Verification

```bash
bash run.sh                 # ASan/UBSan 6-type/string/NaN/fuzz tests + 1M & randomized benchmarks
./mem_probe                 # Runtime stack high-water mark & 0-heap check
bash perf_profile.sh        # Linux bare-metal perf stat harness
```

---

## Research Paper & Citation

Full formal proofs (Theorems 1–5), Cachegrind cache/branch profiling, and experimental tables are in [`nexus_paper.pdf`](nexus_paper.pdf) ([`nexus_paper.tex`](nexus_paper.tex)).

```bibtex
@misc{abdelhamid2026nexussort,
  author       = {Abdelhamid, Ibrahim},
  title        = {NexusSort: Zero-Heap, Stack-Bounded In-Place Integer Sorting from Exact Minimal-Write Directories to General Numeric Radix},
  year         = {2026},
  howpublished = {\url{https://github.com/Abdelhamid-Ibrahim/nexussort}}
}
```

## License

MIT License — Copyright (c) 2026 Ibrahim Abdelhamid. See [LICENSE](LICENSE).
