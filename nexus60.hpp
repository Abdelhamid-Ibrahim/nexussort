#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace nexus60 {

using U = std::uint32_t;
using U64 = std::uint64_t;

namespace detail {

template <class T>
struct KeyCodec;

template <>
struct KeyCodec<std::uint32_t> {
    using UKey = std::uint32_t;
    static constexpr int BITS = 32;
    static inline UKey encode(std::uint32_t x) { return x; }
};

template <>
struct KeyCodec<std::uint64_t> {
    using UKey = std::uint64_t;
    static constexpr int BITS = 64;
    static inline UKey encode(std::uint64_t x) { return x; }
};

template <>
struct KeyCodec<std::int32_t> {
    using UKey = std::uint32_t;
    static constexpr int BITS = 32;
    static inline UKey encode(std::int32_t x) {
        return static_cast<UKey>(x) ^ (UKey(1) << 31);
    }
};

template <>
struct KeyCodec<std::int64_t> {
    using UKey = std::uint64_t;
    static constexpr int BITS = 64;
    static inline UKey encode(std::int64_t x) {
        return static_cast<UKey>(x) ^ (UKey(1) << 63);
    }
};

template <>
struct KeyCodec<float> {
    using UKey = std::uint32_t;
    static constexpr int BITS = 32;
    static inline UKey encode(float x) {
        UKey u;
        std::memcpy(&u, &x, sizeof(u));
        UKey mask = (UKey(0) - (u >> 31)) | (UKey(1) << 31);
        return u ^ mask;
    }
};

template <>
struct KeyCodec<double> {
    using UKey = std::uint64_t;
    static constexpr int BITS = 64;
    static inline UKey encode(double x) {
        UKey u;
        std::memcpy(&u, &x, sizeof(u));
        UKey mask = (UKey(0) - (u >> 63)) | (UKey(1) << 63);
        return u ^ mask;
    }
};

template <class T>
inline void cswap(T& a, T& b) {
    T lo = a < b ? a : b;
    T hi = a < b ? b : a;
    a = lo;
    b = hi;
}

template <class T>
inline void insertion_sort(T* a, U n) {
    for (U i = 1; i < n; ++i) {
        T x = a[i];
        U j = i;
        while (j > 0 && a[j - 1] > x) {
            a[j] = a[j - 1];
            --j;
        }
        a[j] = x;
    }
}

template <class T>
inline void small_sort(T* a, U n) {
    if (n <= 1) return;
    if (n == 2) { cswap(a[0], a[1]); return; }
    if (n == 3) { cswap(a[0], a[1]); cswap(a[1], a[2]); cswap(a[0], a[1]); return; }
    if (n == 4) {
        cswap(a[0], a[1]); cswap(a[2], a[3]);
        cswap(a[0], a[2]); cswap(a[1], a[3]);
        cswap(a[1], a[2]);
        return;
    }
    if (n == 8) {
        cswap(a[0], a[1]); cswap(a[2], a[3]); cswap(a[4], a[5]); cswap(a[6], a[7]);
        cswap(a[0], a[2]); cswap(a[1], a[3]); cswap(a[4], a[6]); cswap(a[5], a[7]);
        cswap(a[1], a[2]); cswap(a[5], a[6]);
        cswap(a[0], a[4]); cswap(a[1], a[5]); cswap(a[2], a[6]); cswap(a[3], a[7]);
        cswap(a[2], a[4]); cswap(a[3], a[5]);
        cswap(a[1], a[2]); cswap(a[3], a[4]); cswap(a[5], a[6]);
        return;
    }
    insertion_sort(a, n);
}

// 32 KiB scratch buffer + 4 KiB shared histogram lanes = 36 KiB total.
template <class T>
struct Workspace {
    static constexpr U SCRATCH_CAP = 32768u / sizeof(T);
    T tmp[SCRATCH_CAP];
    U c0[256];
    U c1[256];
    U c2[256];
    U c3[256];
};

template <class T, class UKey>
inline void lsd_scratch_sort(T* a, U n, UKey diff_mask, Workspace<T>& ws);

template <class T, class UKey>
inline void msd_radix(T* a, U n, int shift, UKey diff_mask, Workspace<T>& ws);

// Out-of-place L1-resident LSD radix sort reading from `src_in` and writing final result to `dst_out`.
template <class T, class UKey>
inline void lsd_scratch_sort_from(const T* src_in, T* dst_out, U n, UKey diff_mask, Workspace<T>& ws) {
    if (n <= 32) {
        if (src_in != dst_out) std::memcpy(dst_out, src_in, n * sizeof(T));
        small_sort(dst_out, n);
        return;
    }
    if (diff_mask == 0) {
        if (src_in != dst_out) std::memcpy(dst_out, src_in, n * sizeof(T));
        return;
    }

    constexpr int BITS = KeyCodec<T>::BITS;
    // Count active passes so the final pass lands directly in dst_out when possible.
    int active_shifts[8];
    int npasses = 0;
    for (int shift = 0; shift < BITS; shift += 8) {
        if (((diff_mask >> shift) & UKey(255)) != 0) active_shifts[npasses++] = shift;
    }
    if (npasses == 0) {
        if (src_in != dst_out) std::memcpy(dst_out, src_in, n * sizeof(T));
        return;
    }

    const T* src = src_in;
    T* dst = (npasses & 1) ? dst_out : ws.tmp;
    for (int p = 0; p < npasses; ++p) {
        int shift = active_shifts[p];
        U* count = ws.c0;
        std::memset(count, 0, 256 * sizeof(U));
        for (U i = 0; i < n; ++i) {
            ++count[(KeyCodec<T>::encode(src[i]) >> shift) & 255u];
        }
        U sum = 0;
        bool single_bucket = false;
        for (U b = 0; b < 256; ++b) {
            U c = count[b];
            if (c == n) { single_bucket = true; break; }
            count[b] = sum;
            sum += c;
        }
        if (single_bucket) {
            if (p == npasses - 1 && src != dst_out) {
                std::memcpy(dst_out, src, n * sizeof(T));
            }
            continue;
        }
        for (U i = 0; i < n; ++i) {
            T x = src[i];
            dst[count[(KeyCodec<T>::encode(x) >> shift) & 255u]++] = x;
        }
        src = dst;
        dst = (dst == dst_out) ? ws.tmp : dst_out;
    }
    if (src != dst_out) {
        std::memcpy(dst_out, src, n * sizeof(T));
    }
}

// Scatter `src[0..n)` into `dst[0..n)` on `shift` and recursively finish in `dst`.
template <class T, class UKey>
inline void msd_radix_scatter(const T* src, T* dst, U n, int shift, UKey diff_mask, Workspace<T>& ws) {
    while (shift >= 0 && ((diff_mask >> shift) & UKey(255)) == 0) shift -= 8;
    if (shift < 0 || n <= 1) {
        if (n && src != dst) std::memcpy(dst, src, n * sizeof(T));
        return;
    }
    if (n <= Workspace<T>::SCRATCH_CAP) {
        lsd_scratch_sort_from(src, dst, n, diff_mask, ws);
        return;
    }

    std::memset(ws.c0, 0, 256 * sizeof(U));
    std::memset(ws.c1, 0, 256 * sizeof(U));
    std::memset(ws.c2, 0, 256 * sizeof(U));
    std::memset(ws.c3, 0, 256 * sizeof(U));
    U i = 0;
    for (; i + 4 <= n; i += 4) {
        ++ws.c0[(KeyCodec<T>::encode(src[i]) >> shift) & 255u];
        ++ws.c1[(KeyCodec<T>::encode(src[i + 1]) >> shift) & 255u];
        ++ws.c2[(KeyCodec<T>::encode(src[i + 2]) >> shift) & 255u];
        ++ws.c3[(KeyCodec<T>::encode(src[i + 3]) >> shift) & 255u];
    }
    for (; i < n; ++i) ++ws.c0[(KeyCodec<T>::encode(src[i]) >> shift) & 255u];

    U* cursor = ws.c0;
    U end_pos[256];
    U sum = 0;
    for (U b = 0; b < 256; ++b) {
        U c = ws.c0[b] + ws.c1[b] + ws.c2[b] + ws.c3[b];
        if (c == n) {
            msd_radix_scatter(src, dst, n, shift - 8, diff_mask, ws);
            return;
        }
        cursor[b] = sum;
        sum += c;
        end_pos[b] = sum;
    }

    for (U j = 0; j < n; ++j) {
        T x = src[j];
        dst[cursor[(KeyCodec<T>::encode(x) >> shift) & 255u]++] = x;
    }

    if (shift == 0) return;
    U prev = 0;
    UKey next_mask = diff_mask & ((UKey(1) << shift) - UKey(1));
    for (U b = 0; b < 256; ++b) {
        U b_end = end_pos[b];
        U count = b_end - prev;
        if (count > 1) {
            if (count <= Workspace<T>::SCRATCH_CAP) {
                lsd_scratch_sort(dst + prev, count, next_mask, ws);
            } else {
                msd_radix(dst + prev, count, shift - 8, next_mask, ws);
            }
        }
        prev = b_end;
    }
}

// Out-of-place L1-resident LSD radix sort for n <= SCRATCH_CAP.
template <class T, class UKey>
inline void lsd_scratch_sort(T* a, U n, UKey diff_mask, Workspace<T>& ws) {
    if (n <= 32) {
        small_sort(a, n);
        return;
    }
    if (diff_mask == 0) return;

    constexpr int BITS = KeyCodec<T>::BITS;
    T* src = a;
    T* dst = ws.tmp;
    bool in_tmp = false;

    for (int shift = 0; shift < BITS; shift += 8) {
        if (((diff_mask >> shift) & UKey(255)) == 0) continue;

        U* count = ws.c0;
        std::memset(count, 0, 256 * sizeof(U));
        for (U i = 0; i < n; ++i) {
            ++count[(KeyCodec<T>::encode(src[i]) >> shift) & 255u];
        }

        U sum = 0;
        bool single_bucket = false;
        for (U b = 0; b < 256; ++b) {
            U c = count[b];
            if (c == n) {
                single_bucket = true;
                break;
            }
            count[b] = sum;
            sum += c;
        }
        if (single_bucket) continue;

        for (U i = 0; i < n; ++i) {
            T x = src[i];
            dst[count[(KeyCodec<T>::encode(x) >> shift) & 255u]++] = x;
        }

        std::swap(src, dst);
        in_tmp = !in_tmp;
    }

    if (in_tmp) {
        std::memcpy(a, ws.tmp, n * sizeof(T));
    }
}

// In-place 8-bit MSD radix with 32-way prefetched cycle permutation.
// Per-level stack frame only holds end_pos[256] (1 KiB); histograms live in ws.
template <class T, class UKey>
inline void msd_radix(T* a, U n, int shift, UKey diff_mask, Workspace<T>& ws) {
    while (shift >= 0 && ((diff_mask >> shift) & UKey(255)) == 0) {
        shift -= 8;
    }
    if (shift < 0 || n <= 1) return;

    if (n <= Workspace<T>::SCRATCH_CAP) {
        lsd_scratch_sort(a, n, diff_mask, ws);
        return;
    }

    std::memset(ws.c0, 0, 256 * sizeof(U));
    std::memset(ws.c1, 0, 256 * sizeof(U));
    std::memset(ws.c2, 0, 256 * sizeof(U));
    std::memset(ws.c3, 0, 256 * sizeof(U));

    U i = 0;
    for (; i + 4 <= n; i += 4) {
        ++ws.c0[(KeyCodec<T>::encode(a[i]) >> shift) & 255u];
        ++ws.c1[(KeyCodec<T>::encode(a[i + 1]) >> shift) & 255u];
        ++ws.c2[(KeyCodec<T>::encode(a[i + 2]) >> shift) & 255u];
        ++ws.c3[(KeyCodec<T>::encode(a[i + 3]) >> shift) & 255u];
    }
    for (; i < n; ++i) {
        ++ws.c0[(KeyCodec<T>::encode(a[i]) >> shift) & 255u];
    }

    U* cursor = ws.c0;
    U end_pos[256];
    U sum = 0;
    for (U b = 0; b < 256; ++b) {
        U c = ws.c0[b] + ws.c1[b] + ws.c2[b] + ws.c3[b];
        if (c == n) {
            msd_radix(a, n, shift - 8, diff_mask, ws);
            return;
        }
        cursor[b] = sum;
        sum += c;
        end_pos[b] = sum;
    }

    constexpr U B = 32;
    const U stride = 1u << (31 - __builtin_clz(n / B));
    struct Pending { T x; U j; };
    Pending q[B];
    auto reserve = [&](T x) {
        U b = static_cast<U>((KeyCodec<T>::encode(x) >> shift) & 255u);
        U j = cursor[b]++;
        __builtin_prefetch(a + j, 1, 1);
        return Pending{x, j};
    };
    for (U k = 0; k < B; ++k) q[k] = reserve(a[(k + 1) * stride - 1]);
    U live = B;
    while (live) {
        U k = 0;
        for (; k + 4 <= live; k += 4) {
            T y[4];
            bool hole = false;
            for (U r = 0; r < 4; ++r) {
                U j = q[k + r].j;
                y[r] = a[j];
                hole |= (j < B * stride && !((j + 1) & (stride - 1)));
            }
            if (hole) break;
            for (U r = 0; r < 4; ++r) {
                a[q[k + r].j] = q[k + r].x;
                q[k + r] = reserve(y[r]);
            }
        }
        for (; k < live; ++k) {
            Pending item = q[k];
            T y = a[item.j];
            a[item.j] = item.x;
            if (item.j >= B * stride || ((item.j + 1) & (stride - 1))) {
                q[k] = reserve(y);
            } else {
                q[k] = q[--live];
            }
        }
    }

    for (U b = 0; b < 256; ++b) {
        U b_end = end_pos[b];
        while (cursor[b] < b_end) {
            U pos = cursor[b];
            T x = a[pos];
            U target = static_cast<U>((KeyCodec<T>::encode(x) >> shift) & 255u);
            if (target == b) {
                ++cursor[b];
                continue;
            }
            while (true) {
                U dst_idx = cursor[target]++;
                T y = a[dst_idx];
                a[dst_idx] = x;
                x = y;
                target = static_cast<U>((KeyCodec<T>::encode(x) >> shift) & 255u);
                if (target == b) {
                    a[pos] = x;
                    ++cursor[b];
                    break;
                }
            }
        }
    }

    if (shift == 0) return;

    U prev = 0;
    UKey next_mask = diff_mask & ((UKey(1) << shift) - UKey(1));
    for (U b = 0; b < 256; ++b) {
        U b_end = end_pos[b];
        U count = b_end - prev;
        if (count > 1) {
            if (count <= Workspace<T>::SCRATCH_CAP) {
                lsd_scratch_sort(a + prev, count, next_mask, ws);
            } else {
                msd_radix(a + prev, count, shift - 8, next_mask, ws);
            }
        }
        prev = b_end;
    }
}

template <class T>
inline U partition_nans(T* a, U n) {
    if constexpr (std::is_floating_point_v<T>) {
        U m = 0;
        for (U i = 0; i < n; ++i) {
            if (!std::isnan(a[i])) {
                if (m != i) std::swap(a[m], a[i]);
                ++m;
            }
        }
        return m;
    } else {
        return n;
    }
}

template <class T>
inline void sort_numeric(T* a, U n) {
    using UKey = typename KeyCodec<T>::UKey;
    n = partition_nans(a, n);
    if (n <= 1) return;
    if (n <= 32) {
        small_sort(a, n);
        return;
    }

    UKey first = KeyCodec<T>::encode(a[0]);
    UKey diff = 0;
    bool sorted = true;
    T prev = a[0];
    for (U i = 1; i < n; ++i) {
        T cur = a[i];
        diff |= (KeyCodec<T>::encode(cur) ^ first);
        sorted &= !(cur < prev);
        prev = cur;
    }
    if (sorted || diff == 0) return;

    Workspace<T> ws;
    if (n <= Workspace<T>::SCRATCH_CAP) {
        lsd_scratch_sort(a, n, diff, ws);
        return;
    }

    int top_shift = KeyCodec<T>::BITS - 8;
    while (top_shift > 0 && ((diff >> top_shift) & UKey(255)) == 0) {
        top_shift -= 8;
    }
    // Use an 11-bit (2048-bucket) top pass for very large arrays (n >= 4M) when > 18 bits vary.
    if (n >= 4000000u && top_shift >= 16) {
        int top_bit = KeyCodec<T>::BITS - 1;
        while (top_bit > 0 && ((diff >> top_bit) & UKey(1)) == 0) --top_bit;
        if (top_bit >= 18) {
            int s11 = top_bit - 10;
            constexpr U B11 = 2048;
            U cursor11[B11]{};
            U end11[B11];
            for (U i = 0; i < n; ++i) {
                ++cursor11[(KeyCodec<T>::encode(a[i]) >> s11) & 2047u];
            }
            U sum = 0;
            bool single = false;
            for (U b = 0; b < B11; ++b) {
                U c = cursor11[b];
                if (c == n) { single = true; break; }
                cursor11[b] = sum;
                sum += c;
                end11[b] = sum;
            }
            if (!single) {
                constexpr U B = 32;
                const U stride = 1u << (31 - __builtin_clz(n / B));
                struct Pending { T x; U j; };
                Pending q[B];
                auto reserve = [&](T x) {
                    U b = static_cast<U>((KeyCodec<T>::encode(x) >> s11) & 2047u);
                    U j = cursor11[b]++;
                    __builtin_prefetch(a + j, 1, 1);
                    return Pending{x, j};
                };
                for (U k = 0; k < B; ++k) q[k] = reserve(a[(k + 1) * stride - 1]);
                U live = B;
                while (live) {
                    U k = 0;
                    for (; k + 4 <= live; k += 4) {
                        T y[4];
                        bool hole = false;
                        for (U r = 0; r < 4; ++r) {
                            U j = q[k + r].j;
                            y[r] = a[j];
                            hole |= (j < B * stride && !((j + 1) & (stride - 1)));
                        }
                        if (hole) break;
                        for (U r = 0; r < 4; ++r) {
                            a[q[k + r].j] = q[k + r].x;
                            q[k + r] = reserve(y[r]);
                        }
                    }
                    for (; k < live; ++k) {
                        Pending item = q[k];
                        T y = a[item.j];
                        a[item.j] = item.x;
                        if (item.j >= B * stride || ((item.j + 1) & (stride - 1))) {
                            q[k] = reserve(y);
                        } else {
                            q[k] = q[--live];
                        }
                    }
                }
                for (U b = 0; b < B11; ++b) {
                    U b_end = end11[b];
                    while (cursor11[b] < b_end) {
                        U pos = cursor11[b];
                        T x = a[pos];
                        U target = static_cast<U>((KeyCodec<T>::encode(x) >> s11) & 2047u);
                        if (target == b) { ++cursor11[b]; continue; }
                        while (true) {
                            U dst_idx = cursor11[target]++;
                            T y = a[dst_idx];
                            a[dst_idx] = x;
                            x = y;
                            target = static_cast<U>((KeyCodec<T>::encode(x) >> s11) & 2047u);
                            if (target == b) { a[pos] = x; ++cursor11[b]; break; }
                        }
                    }
                }
                UKey next_mask = diff & ((UKey(1) << s11) - UKey(1));
                int next_shift = 0;
                while (next_shift + 8 < s11) next_shift += 8;
                U prev_end = 0;
                for (U b = 0; b < B11; ++b) {
                    U b_end = end11[b];
                    U cnt = b_end - prev_end;
                    if (cnt > 1) {
                        if (cnt <= Workspace<T>::SCRATCH_CAP) {
                            lsd_scratch_sort(a + prev_end, cnt, next_mask, ws);
                        } else {
                            msd_radix(a + prev_end, cnt, next_shift, next_mask, ws);
                        }
                    }
                    prev_end = b_end;
                }
                return;
            }
        }
    }
    msd_radix(a, n, top_shift, diff, ws);
}

template <class T>
inline void parallel_sort_numeric(T* a, U n, int depth = 0) {
    using UKey = typename KeyCodec<T>::UKey;
    if (depth == 0) n = partition_nans(a, n);
    if (n < 65536u || depth >= 3) {
        sort_numeric(a, n);
        return;
    }

    unsigned hw = std::thread::hardware_concurrency();
    unsigned nthreads = hw ? std::min<unsigned>(hw, 16u) : 4u;
    if (nthreads <= 1) {
        sort_numeric(a, n);
        return;
    }

    // Parallel diff/sorted pre-scan across nthreads chunks.
    UKey first = KeyCodec<T>::encode(a[0]);
    struct ScanRes { UKey diff; bool sorted; };
    std::vector<ScanRes> scans(nthreads, {0, true});
    {
        std::vector<std::thread> ths;
        ths.reserve(nthreads - 1);
        auto scan_chunk = [&](unsigned tid) {
            U lo = static_cast<U>((std::uint64_t(n) * tid) / nthreads);
            U hi = static_cast<U>((std::uint64_t(n) * (tid + 1)) / nthreads);
            if (lo >= hi) return;
            UKey d = 0;
            bool s = true;
            U start = (lo == 0) ? 1u : lo;
            T prev = a[start - 1];
            for (U i = start; i < hi; ++i) {
                T cur = a[i];
                d |= (KeyCodec<T>::encode(cur) ^ first);
                s &= !(cur < prev);
                prev = cur;
            }
            scans[tid] = {d, s};
        };
        for (unsigned t = 1; t < nthreads; ++t) ths.emplace_back(scan_chunk, t);
        scan_chunk(0);
        for (auto& th : ths) th.join();
    }

    UKey diff = 0;
    bool sorted = true;
    for (unsigned t = 0; t < nthreads; ++t) {
        diff |= scans[t].diff;
        sorted &= scans[t].sorted;
    }
    if (sorted || diff == 0) return;

    int top_shift = KeyCodec<T>::BITS - 8;
    while (top_shift > 0 && ((diff >> top_shift) & UKey(255)) == 0) {
        top_shift -= 8;
    }

    // Parallel local histograms across nthreads chunks (1 KiB per thread).
    struct Hist { U c[256]; };
    std::vector<Hist> hists(nthreads);
    {
        std::vector<std::thread> ths;
        ths.reserve(nthreads - 1);
        auto hist_chunk = [&](unsigned tid) {
            U lo = static_cast<U>((std::uint64_t(n) * tid) / nthreads);
            U hi = static_cast<U>((std::uint64_t(n) * (tid + 1)) / nthreads);
            U* c = hists[tid].c;
            std::memset(c, 0, 256 * sizeof(U));
            for (U i = lo; i < hi; ++i) {
                ++c[(KeyCodec<T>::encode(a[i]) >> top_shift) & 255u];
            }
        };
        for (unsigned t = 1; t < nthreads; ++t) ths.emplace_back(hist_chunk, t);
        hist_chunk(0);
        for (auto& th : ths) th.join();
    }

    // Compute global bucket boundaries and per-thread disjoint write offsets.
    U end_pos[256];
    std::vector<Hist> offsets(nthreads);
    U sum = 0;
    for (U b = 0; b < 256; ++b) {
        U b_start = sum;
        for (unsigned t = 0; t < nthreads; ++t) {
            offsets[t].c[b] = sum;
            sum += hists[t].c[b];
        }
        if (sum - b_start == n) {
            parallel_sort_numeric(a, n, depth + 1);
            return;
        }
        end_pos[b] = sum;
    }

    // Parallel L1-cache-line-buffered scatter (64-byte blocks per bucket) into tmp,
    // then copy back to a (or directly sort sub-buckets in parallel).
    if (n >= 262144u) {
        std::vector<T> tmp(n);
        constexpr U BUF_CAP = 64u / sizeof(T) > 0 ? 64u / sizeof(T) : 8u; // 16 for 32-bit, 8 for 64-bit
        {
            std::vector<std::thread> ths;
            ths.reserve(nthreads - 1);
            auto scatter_chunk = [&](unsigned tid) {
                U lo = static_cast<U>((std::uint64_t(n) * tid) / nthreads);
                U hi = static_cast<U>((std::uint64_t(n) * (tid + 1)) / nthreads);
                U* off = offsets[tid].c;
                T buf[256][BUF_CAP];
                U cnt[256]{};
                for (U i = lo; i < hi; ++i) {
                    T x = a[i];
                    U b = static_cast<U>((KeyCodec<T>::encode(x) >> top_shift) & 255u);
                    U c = cnt[b];
                    buf[b][c++] = x;
                    if (c == BUF_CAP) {
                        std::memcpy(tmp.data() + off[b], buf[b], BUF_CAP * sizeof(T));
                        off[b] += BUF_CAP;
                        c = 0;
                    }
                    cnt[b] = c;
                }
                for (U b = 0; b < 256; ++b) {
                    if (cnt[b]) {
                        std::memcpy(tmp.data() + off[b], buf[b], cnt[b] * sizeof(T));
                    }
                }
            };
            for (unsigned t = 1; t < nthreads; ++t) ths.emplace_back(scatter_chunk, t);
            scatter_chunk(0);
            for (auto& th : ths) th.join();
        }

        if (top_shift == 0) {
            std::vector<std::thread> ths;
            ths.reserve(nthreads - 1);
            auto copy_chunk = [&](unsigned tid) {
                U lo = static_cast<U>((std::uint64_t(n) * tid) / nthreads);
                U hi = static_cast<U>((std::uint64_t(n) * (tid + 1)) / nthreads);
                if (lo < hi) std::memcpy(a + lo, tmp.data() + lo, (hi - lo) * sizeof(T));
            };
            for (unsigned t = 1; t < nthreads; ++t) ths.emplace_back(copy_chunk, t);
            copy_chunk(0);
            for (auto& th : ths) th.join();
            return;
        }

        // Sort each bucket from tmp -> a in parallel (copying bucket back to a after sorting).
        struct Task { U start, count; };
        Task tasks[256];
        U ntasks = 0;
        U prev_end = 0;
        for (U b = 0; b < 256; ++b) {
            U count = end_pos[b] - prev_end;
            if (count > 0) tasks[ntasks++] = Task{prev_end, count};
            prev_end = end_pos[b];
        }
        UKey next_mask = diff & ((UKey(1) << top_shift) - UKey(1));
        std::atomic<U> next_idx{0};
        auto worker = [&]() {
            Workspace<T> local_ws;
            while (true) {
                U idx = next_idx.fetch_add(1, std::memory_order_relaxed);
                if (idx >= ntasks) break;
                U st = tasks[idx].start, cnt = tasks[idx].count;
                if (cnt <= 1) {
                    if (cnt == 1) a[st] = tmp[st];
                } else {
                    msd_radix_scatter(tmp.data() + st, a + st, cnt, top_shift - 8, next_mask, local_ws);
                }
            }
        };
        unsigned wt = std::min<unsigned>(nthreads, ntasks);
        std::vector<std::thread> threads;
        threads.reserve(wt - 1);
        for (unsigned t = 1; t < wt; ++t) threads.emplace_back(worker);
        worker();
        for (auto& th : threads) th.join();
        return;
    }

    U cursor[256];
    for (U b = 0; b < 256; ++b) cursor[b] = offsets[0].c[b];

    constexpr U B = 32;
    const U stride = 1u << (31 - __builtin_clz(n / B));
    struct Pending { T x; U j; };
    Pending q[B];
    auto reserve = [&](T x) {
        U b = static_cast<U>((KeyCodec<T>::encode(x) >> top_shift) & 255u);
        U j = cursor[b]++;
        __builtin_prefetch(a + j, 1, 1);
        return Pending{x, j};
    };
    for (U k = 0; k < B; ++k) q[k] = reserve(a[(k + 1) * stride - 1]);
    U live = B;
    while (live) {
        U k = 0;
        for (; k + 4 <= live; k += 4) {
            T y[4];
            bool hole = false;
            for (U r = 0; r < 4; ++r) {
                U j = q[k + r].j;
                y[r] = a[j];
                hole |= (j < B * stride && !((j + 1) & (stride - 1)));
            }
            if (hole) break;
            for (U r = 0; r < 4; ++r) {
                a[q[k + r].j] = q[k + r].x;
                q[k + r] = reserve(y[r]);
            }
        }
        for (; k < live; ++k) {
            Pending item = q[k];
            T y = a[item.j];
            a[item.j] = item.x;
            if (item.j >= B * stride || ((item.j + 1) & (stride - 1))) {
                q[k] = reserve(y);
            } else {
                q[k] = q[--live];
            }
        }
    }

    for (U b = 0; b < 256; ++b) {
        U b_end = end_pos[b];
        while (cursor[b] < b_end) {
            U pos = cursor[b];
            T x = a[pos];
            U target = static_cast<U>((KeyCodec<T>::encode(x) >> top_shift) & 255u);
            if (target == b) {
                ++cursor[b];
                continue;
            }
            while (true) {
                U dst_idx = cursor[target]++;
                T y = a[dst_idx];
                a[dst_idx] = x;
                x = y;
                target = static_cast<U>((KeyCodec<T>::encode(x) >> top_shift) & 255u);
                if (target == b) {
                    a[pos] = x;
                    ++cursor[b];
                    break;
                }
            }
        }
    }

    if (top_shift == 0) return;

    // Handle any dominant skewed bucket recursively in parallel; work-steal the rest.
    struct Task { U start, count; };
    Task tasks[256];
    U ntasks = 0;
    U prev_end = 0;
    Task dominant{0, 0};
    for (U b = 0; b < 256; ++b) {
        U count = end_pos[b] - prev_end;
        if (count > 1) {
            if (count > n / 2 && count >= 65536u) {
                dominant = Task{prev_end, count};
            } else {
                tasks[ntasks++] = Task{prev_end, count};
            }
        }
        prev_end = end_pos[b];
    }

    UKey next_mask = diff & ((UKey(1) << top_shift) - UKey(1));
    if (ntasks > 0) {
        unsigned wt = std::min<unsigned>(nthreads, ntasks);
        if (wt <= 1) {
            Workspace<T> ws;
            for (U t = 0; t < ntasks; ++t) {
                msd_radix(a + tasks[t].start, tasks[t].count, top_shift - 8, next_mask, ws);
            }
        } else {
            std::atomic<U> next_idx{0};
            auto worker = [&]() {
                Workspace<T> local_ws;
                while (true) {
                    U idx = next_idx.fetch_add(1, std::memory_order_relaxed);
                    if (idx >= ntasks) break;
                    msd_radix(a + tasks[idx].start, tasks[idx].count, top_shift - 8, next_mask, local_ws);
                }
            };
            std::vector<std::thread> threads;
            threads.reserve(wt - 1);
            for (unsigned t = 1; t < wt; ++t) threads.emplace_back(worker);
            worker();
            for (auto& th : threads) th.join();
        }
    }
    if (dominant.count > 1) {
        parallel_sort_numeric(a + dominant.start, dominant.count, depth + 1);
    }
}

// In-place 257-bucket MSD American Flag Sort for std::string / std::string_view.
// Bucket 0 holds strings of length == depth (already sorted at this depth).
// Depth is capped at 16 to keep stack usage <= 33 KiB; deeper ties fall back to std::sort.
template <class Str>
inline void msd_string_radix(Str* a, U n, std::size_t depth) {
    if (n <= 32) {
        std::sort(a, a + n);
        return;
    }
    if (depth >= 16) {
        std::sort(a, a + n, [depth](const Str& x, const Str& y) {
            std::size_t lx = x.size(), ly = y.size();
            std::size_t m = lx < ly ? lx : ly;
            if (m > depth) {
                int cmp = std::memcmp(x.data() + depth, y.data() + depth, m - depth);
                if (cmp != 0) return cmp < 0;
            }
            return lx < ly;
        });
        return;
    }

    auto bucket_of = [depth](const Str& s) -> U {
        return depth < s.size() ? static_cast<U>(static_cast<unsigned char>(s[depth])) + 1u : 0u;
    };

    U count[257]{};
    for (U i = 0; i < n; ++i) {
        ++count[bucket_of(a[i])];
    }

    U cursor[257];
    U end_pos[257];
    U sum = 0;
    for (U b = 0; b < 257; ++b) {
        U c = count[b];
        if (c == n) {
            if (b == 0) return; // All strings ended at depth; all equal.
            msd_string_radix(a, n, depth + 1);
            return;
        }
        cursor[b] = sum;
        sum += c;
        end_pos[b] = sum;
    }

    for (U b = 0; b < 257; ++b) {
        U b_end = end_pos[b];
        while (cursor[b] < b_end) {
            U pos = cursor[b];
            U target = bucket_of(a[pos]);
            if (target == b) {
                ++cursor[b];
                continue;
            }
            Str cur = std::move(a[pos]);
            while (true) {
                U dst = cursor[target]++;
                std::swap(cur, a[dst]);
                target = bucket_of(cur);
                if (target == b) {
                    a[pos] = std::move(cur);
                    ++cursor[b];
                    break;
                }
            }
        }
    }

    // Bucket 0 has length == depth (all identical up to depth); skip it.
    U prev = end_pos[0];
    for (U b = 1; b < 257; ++b) {
        U b_end = end_pos[b];
        U cnt = b_end - prev;
        if (cnt > 1) {
            msd_string_radix(a + prev, cnt, depth + 1);
        }
        prev = b_end;
    }
}

template <class T, class Proj, class UKey>
inline void msd_proj_radix(T* a, U n, int shift, UKey diff_mask, Proj& proj) {
    while (shift >= 0 && ((diff_mask >> shift) & UKey(255)) == 0) {
        shift -= 8;
    }
    if (shift < 0 || n <= 32) {
        std::sort(a, a + n, [&](const T& x, const T& y) { return proj(x) < proj(y); });
        return;
    }

    using Key = std::decay_t<decltype(proj(a[0]))>;
    U count[256]{};
    for (U i = 0; i < n; ++i) {
        ++count[(KeyCodec<Key>::encode(proj(a[i])) >> shift) & 255u];
    }

    U cursor[256];
    U end_pos[256];
    U sum = 0;
    for (U b = 0; b < 256; ++b) {
        U c = count[b];
        if (c == n) {
            msd_proj_radix(a, n, shift - 8, diff_mask, proj);
            return;
        }
        cursor[b] = sum;
        sum += c;
        end_pos[b] = sum;
    }

    for (U b = 0; b < 256; ++b) {
        U b_end = end_pos[b];
        while (cursor[b] < b_end) {
            U pos = cursor[b];
            U target = static_cast<U>((KeyCodec<Key>::encode(proj(a[pos])) >> shift) & 255u);
            if (target == b) {
                ++cursor[b];
                continue;
            }
            T cur = std::move(a[pos]);
            while (true) {
                U dst = cursor[target]++;
                std::swap(cur, a[dst]);
                target = static_cast<U>((KeyCodec<Key>::encode(proj(cur)) >> shift) & 255u);
                if (target == b) {
                    a[pos] = std::move(cur);
                    ++cursor[b];
                    break;
                }
            }
        }
    }

    if (shift == 0) return;

    U prev = 0;
    UKey next_mask = diff_mask & ((UKey(1) << shift) - UKey(1));
    for (U b = 0; b < 256; ++b) {
        U b_end = end_pos[b];
        U cnt = b_end - prev;
        if (cnt > 1) {
            msd_proj_radix(a + prev, cnt, shift - 8, next_mask, proj);
        }
        prev = b_end;
    }
}

template <class T>
struct is_nexus_numeric : std::false_type {};
template <> struct is_nexus_numeric<std::uint32_t> : std::true_type {};
template <> struct is_nexus_numeric<std::uint64_t> : std::true_type {};
template <> struct is_nexus_numeric<std::int32_t>  : std::true_type {};
template <> struct is_nexus_numeric<std::int64_t>  : std::true_type {};
template <> struct is_nexus_numeric<float>         : std::true_type {};
template <> struct is_nexus_numeric<double>        : std::true_type {};

template <class T>
struct is_nexus_string : std::false_type {};
template <> struct is_nexus_string<std::string>      : std::true_type {};
template <> struct is_nexus_string<std::string_view> : std::true_type {};

} // namespace detail

// Zero-heap, <64 KiB stack sorters for 32/64-bit unsigned, signed, and finite IEEE-754 floats.
inline void sort(std::uint32_t* a, U n) { detail::sort_numeric(a, n); }
inline void sort(std::uint64_t* a, U n) { detail::sort_numeric(a, n); }
inline void sort(std::int32_t* a, U n)  { detail::sort_numeric(a, n); }
inline void sort(std::int64_t* a, U n)  { detail::sort_numeric(a, n); }
inline void sort(float* a, U n)         { detail::sort_numeric(a, n); }
inline void sort(double* a, U n)        { detail::sort_numeric(a, n); }

// In-place MSD string radix sorters (<33 KiB stack).
inline void sort(std::string* a, U n)      { if (n > 1) detail::msd_string_radix(a, n, 0); }
inline void sort(std::string_view* a, U n) { if (n > 1) detail::msd_string_radix(a, n, 0); }

// Unified iterator-range dispatcher: routes numeric primitives and strings to NexusSort,
// and falls back to std::sort for arbitrary structs or non-contiguous iterators.
template <class RandomIt>
inline void sort(RandomIt first, RandomIt last) {
    using T = typename std::iterator_traits<RandomIt>::value_type;
    auto diff = last - first;
    if (diff <= 1) return;
    if constexpr (std::is_pointer_v<RandomIt> ||
                  std::is_same_v<RandomIt, typename std::vector<T>::iterator>) {
        if (static_cast<std::uint64_t>(diff) <= 0xFFFFFFFFULL) {
            U n = static_cast<U>(diff);
            if constexpr (detail::is_nexus_numeric<T>::value) {
                detail::sort_numeric(&*first, n);
                return;
            } else if constexpr (detail::is_nexus_string<T>::value) {
                detail::msd_string_radix(&*first, n, 0);
                return;
            }
        }
    }
    std::sort(first, last);
}

template <class RandomIt, class Compare>
inline void sort(RandomIt first, RandomIt last, Compare comp) {
    using T = typename std::iterator_traits<RandomIt>::value_type;
    if constexpr (std::is_same_v<std::decay_t<Compare>, std::less<T>> ||
                  std::is_same_v<std::decay_t<Compare>, std::less<void>>) {
        sort(first, last);
    } else {
        std::sort(first, last, comp);
    }
}

// Projection-based radix sort for arbitrary structs/records: sort_by(begin, end, proj)
// where proj(elem) returns any 32/64-bit numeric key (uint/int/float/double).
template <class RandomIt, class Proj>
inline void sort_by(RandomIt first, RandomIt last, Proj proj) {
    auto diff_n = last - first;
    if (diff_n <= 1) return;
    using T = typename std::iterator_traits<RandomIt>::value_type;
    using Key = std::decay_t<decltype(proj(*first))>;
    if constexpr ((std::is_pointer_v<RandomIt> ||
                   std::is_same_v<RandomIt, typename std::vector<T>::iterator>) &&
                  detail::is_nexus_numeric<Key>::value) {
        if (static_cast<std::uint64_t>(diff_n) <= 0xFFFFFFFFULL) {
            U n = static_cast<U>(diff_n);
            T* a = &*first;
            if constexpr (std::is_floating_point_v<Key>) {
                U m = 0;
                for (U i = 0; i < n; ++i) {
                    if (!std::isnan(proj(a[i]))) {
                        if (m != i) std::swap(a[m], a[i]);
                        ++m;
                    }
                }
                n = m;
                if (n <= 1) return;
            }
            if (n <= 32) {
                std::sort(a, a + n, [&](const T& x, const T& y) { return proj(x) < proj(y); });
                return;
            }
            using UKey = typename detail::KeyCodec<Key>::UKey;
            UKey first_k = detail::KeyCodec<Key>::encode(proj(a[0]));
            UKey diff = 0;
            bool sorted = true;
            Key prev = proj(a[0]);
            for (U i = 1; i < n; ++i) {
                Key cur = proj(a[i]);
                diff |= (detail::KeyCodec<Key>::encode(cur) ^ first_k);
                sorted &= !(cur < prev);
                prev = cur;
            }
            if (sorted || diff == 0) return;
            int top_shift = detail::KeyCodec<Key>::BITS - 8;
            while (top_shift > 0 && ((diff >> top_shift) & UKey(255)) == 0) {
                top_shift -= 8;
            }
            detail::msd_proj_radix(a, n, top_shift, diff, proj);
            return;
        }
    }
    std::sort(first, last, [&](const T& x, const T& y) { return proj(x) < proj(y); });
}

// Multi-threaded variants (work-stealing across top-level MSD buckets).
inline void parallel_sort(std::uint32_t* a, U n) { detail::parallel_sort_numeric(a, n); }
inline void parallel_sort(std::uint64_t* a, U n) { detail::parallel_sort_numeric(a, n); }
inline void parallel_sort(std::int32_t* a, U n)  { detail::parallel_sort_numeric(a, n); }
inline void parallel_sort(std::int64_t* a, U n)  { detail::parallel_sort_numeric(a, n); }
inline void parallel_sort(float* a, U n)         { detail::parallel_sort_numeric(a, n); }
inline void parallel_sort(double* a, U n)        { detail::parallel_sort_numeric(a, n); }

// Bounded-key overload compatible with nexus58::sort(a, n, K) validation semantics.
// Returns 0 on success, -1 on invalid K or out-of-range key (without modifying a).
inline long sort(U* a, U n, U K) {
    if (!K) return -1;
    if (n == 0) return 0;
    for (U i = 0; i < n; ++i) {
        if (a[i] >= K) return -1;
    }
    sort(a, n);
    return 0;
}

// Unrestricted linear-time exact-minimal-write (w == d) sorter for arbitrary uint32_t keys.
// Packs (key << 32) | original_index into an auxiliary O(n) vector, radix-sorts in O(b*n),
// and permutes `a` in-place along cycles so every write places a final element (w == d).
// Returns the exact number of writes to `a`.
inline long exact_write_sort(U* a, U n) {
    if (n <= 1) return 0;
    std::vector<U64> pairs(n);
    for (U i = 0; i < n; ++i) {
        pairs[i] = (static_cast<U64>(a[i]) << 32) | static_cast<U64>(i);
    }
    sort(pairs.data(), n);

    long writes = 0;
    for (U i = 0; i < n; ++i) {
        U src = static_cast<U>(pairs[i]);
        if (src == i) continue; // Already in final position (or already visited).
        U cur = i;
        U tmp = a[i];
        while (true) {
            U next = static_cast<U>(pairs[cur]);
            pairs[cur] = (pairs[cur] & 0xFFFFFFFF00000000ULL) | cur;
            if (next == i) {
                if (a[cur] != tmp) { a[cur] = tmp; ++writes; }
                break;
            }
            U next_val = a[next];
            if (a[cur] != next_val) { a[cur] = next_val; ++writes; }
            cur = next;
        }
    }
    return writes;
}

// Zero-heap, <34 KiB stack exact-minimal-write (w == d) sorter for arbitrary 2^32 keys
// with at most 1024 distinct keys. Returns exact write count w == d, or -1 if > 1024 distinct keys.
inline long sparse_exact_sort(U* a, U n) {
    if (n <= 1) return 0;
    constexpr U HCAP = 2048; // 50% max load -> up to 1024 distinct keys (~32.3 KiB stack)
    constexpr U HMASK = HCAP - 1;
    constexpr U MAX_DISTINCT = 1024;
    struct Entry { U key, val; };
    Entry ht[HCAP];
    std::uint8_t used[HCAP / 8]{}; // 256 bytes occupancy bitset
    auto is_used = [&](U idx) -> bool { return (used[idx >> 3] >> (idx & 7)) & 1u; };
    auto set_used = [&](U idx) { used[idx >> 3] |= static_cast<std::uint8_t>(1u << (idx & 7)); };

    U distinct = 0;
    for (U i = 0; i < n; ++i) {
        U x = a[i];
        U h = ((x * 0x9E3779B9u) >> 21) & HMASK;
        while (is_used(h)) {
            if (ht[h].key == x) { ++ht[h].val; goto next_elem; }
            h = (h + 1) & HMASK;
        }
        if (distinct >= MAX_DISTINCT) return -1;
        set_used(h);
        ht[h] = {x, 1};
        ++distinct;
        next_elem:;
    }

    U m = 0;
    for (U i = 0; i < HCAP; ++i) {
        if (is_used(i)) ht[m++] = ht[i];
    }
    std::sort(ht, ht + m, [](const Entry& x, const Entry& y) { return x.key < y.key; });

    U end_pos[MAX_DISTINCT];
    U sum = 0;
    for (U i = 0; i < m; ++i) {
        U c = ht[i].val;
        ht[i].val = sum;
        sum += c;
        end_pos[i] = sum;
    }

    std::memset(used, 0, sizeof(used));
    U keys_ht[HCAP];
    std::uint16_t bmap[HCAP];
    for (U i = 0; i < m; ++i) {
        U x = ht[i].key;
        U h = ((x * 0x9E3779B9u) >> 21) & HMASK;
        while (is_used(h)) h = (h + 1) & HMASK;
        set_used(h);
        keys_ht[h] = x;
        bmap[h] = static_cast<std::uint16_t>(i);
    }
    auto find_bucket = [&](U x) -> U {
        U h = ((x * 0x9E3779B9u) >> 21) & HMASK;
        while (keys_ht[h] != x) h = (h + 1) & HMASK;
        return bmap[h];
    };

    long writes = 0;
    for (U b = 0; b < m; ++b) {
        U b_end = end_pos[b];
        while (ht[b].val < b_end) {
            U pos = ht[b].val;
            U x = a[pos];
            U target = find_bucket(x);
            if (target == b) {
                ++ht[b].val;
                continue;
            }
            while (true) {
                U dst = ht[target].val++;
                U y = a[dst];
                if (y != x) { a[dst] = x; ++writes; }
                x = y;
                target = find_bucket(x);
                if (target == b) {
                    if (a[pos] != x) { a[pos] = x; ++writes; }
                    ++ht[b].val;
                    break;
                }
            }
        }
    }
    return writes;
}

} // namespace nexus60
