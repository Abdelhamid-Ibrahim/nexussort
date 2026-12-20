package main

import (
	"fmt"
	"slices"
	"time"
)

func main() {
	const n = 1000000
	var s uint64 = 1101
	nextU64 := func() uint64 {
		s = s*6364136223846793005 + 1442695040888963407
		return s
	}
	base32 := make([]uint32, n)
	for i := 0; i < n; i++ {
		base32[i] = uint32(nextU64() >> 32)
	}
	base64 := make([]uint64, n)
	for i := 0; i < n; i++ {
		base64[i] = nextU64()
	}

	t32 := make([]float64, 7)
	t64 := make([]float64, 7)
	buf32 := make([]uint32, n)
	buf64 := make([]uint64, n)
	for r := 0; r < 7; r++ {
		copy(buf32, base32)
		t0 := time.Now()
		slices.Sort(buf32)
		t32[r] = float64(time.Since(t0).Nanoseconds()) / 1e6

		copy(buf64, base64)
		t1 := time.Now()
		slices.Sort(buf64)
		t64[r] = float64(time.Since(t1).Nanoseconds()) / 1e6
	}
	slices.Sort(t32)
	slices.Sort(t64)
	fmt.Printf("Go slices.Sort u32: %.3f ms | u64: %.3f ms\n", t32[3], t64[3])
}
