#include "nexus60_c.h"
#include "nexus60.hpp"

extern "C" {

void nexus60_sort_u32(uint32_t* a, uint32_t n) { nexus60::sort(a, n); }
void nexus60_sort_u64(uint64_t* a, uint32_t n) { nexus60::sort(a, n); }
void nexus60_sort_i32(int32_t* a, uint32_t n)  { nexus60::sort(a, n); }
void nexus60_sort_i64(int64_t* a, uint32_t n)  { nexus60::sort(a, n); }
void nexus60_sort_f32(float* a, uint32_t n)    { nexus60::sort(a, n); }
void nexus60_sort_f64(double* a, uint32_t n)   { nexus60::sort(a, n); }

void nexus60_parallel_sort_u32(uint32_t* a, uint32_t n) { nexus60::parallel_sort(a, n); }
void nexus60_parallel_sort_u64(uint64_t* a, uint32_t n) { nexus60::parallel_sort(a, n); }

long nexus60_exact_write_u32(uint32_t* a, uint32_t n) { return nexus60::exact_write_sort(a, n); }
long nexus60_sparse_exact_u32(uint32_t* a, uint32_t n) { return nexus60::sparse_exact_sort(a, n); }

}
