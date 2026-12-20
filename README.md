# NexusSort V60

## Overview

`nexus60.hpp` is a zero-heap-allocation, `< 64 KiB` stack-resident hybrid MSD/LSD radix sorter supporting `uint32_t`, `uint64_t`, `int32_t`, `int64_t`, `float`, and `double` arrays without key-domain restrictions, plus a bounded-key `nexus60::sort(a, n, K)` overload.

## Design

- **Zero heap, `< 64 KiB` stack**: Allocates one `36 KiB` `Workspace` (`32 KiB` scratch buffer + `4 KiB` 4-lane histogram) and `1 KiB` `end_pos[256]` per active MSD level (`~40 KiB` worst-case for 32-bit, `~44 KiB` for 64-bit).
- **Strict-aliasing-safe type codecs**: Maps signed integers (sign-bit flip) and IEEE-754 floats/doubles (order-preserving bit transform) without aliasing UB.
- **32-way prefetched MSD radix (`n > SCRATCH_CAP`)**: Uses a 4-way unrolled 256-bucket histogram and a 32-entry prefetching cycle-chasing queue.
- **L1-resident LSD scratch sort (`32 < n <= SCRATCH_CAP`)**: Performs sequential out-of-place counting passes only over bytes that vary (`diff_mask`).
- **Branchless / insertion small sort (`n <= 32`)**: Handles small subarrays with `cswap` networks and insertion sort.

## Verification & Benchmarks

Run `bash run.sh` to execute:
1. `test60.cpp` under ASan + UBSan (`-Wall -Wextra -Wpedantic`) across all 6 numeric types and bounded-key validation cases.
2. `bench60.cpp` (`n = 1,000,000`, 21 runs/mode) comparing `nexus60::sort` against `std::sort` and `nexus58::sort`.
3. `randomized60.cpp` (72 arrays / 144 alternating-order pairs) comparing `nexus60::sort` against `nexus58::sort`.
