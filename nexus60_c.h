#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void nexus60_sort_u32(uint32_t* a, uint32_t n);
void nexus60_sort_u64(uint64_t* a, uint32_t n);
void nexus60_sort_i32(int32_t* a, uint32_t n);
void nexus60_sort_i64(int64_t* a, uint32_t n);
void nexus60_sort_f32(float* a, uint32_t n);
void nexus60_sort_f64(double* a, uint32_t n);

void nexus60_parallel_sort_u32(uint32_t* a, uint32_t n);
void nexus60_parallel_sort_u64(uint64_t* a, uint32_t n);

long nexus60_exact_write_u32(uint32_t* a, uint32_t n);
long nexus60_sparse_exact_u32(uint32_t* a, uint32_t n);

#ifdef __cplusplus
}
#endif
