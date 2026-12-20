package main

import (
	"fmt"
	"slices"
	"time"
)

const scratchCap = 8192

type workspace struct {
	tmp [scratchCap]uint32
	c0  [256]uint32
	c1  [256]uint32
	c2  [256]uint32
	c3  [256]uint32
}

func smallSort(a []uint32) {
	n := len(a)
	for i := 1; i < n; i++ {
		x := a[i]
		j := i
		for j > 0 && a[j-1] > x {
			a[j] = a[j-1]
			j--
		}
		a[j] = x
	}
}

func lsdScratchSort(a []uint32, diffMask uint32, ws *workspace) {
	n := len(a)
	if n <= 32 {
		smallSort(a)
		return
	}
	if diffMask == 0 {
		return
	}
	inTmp := false
	for shift := 0; shift < 32; shift += 8 {
		if ((diffMask >> shift) & 255) == 0 {
			continue
		}
		var count [256]uint32
		if !inTmp {
			for i := 0; i < n; i++ {
				count[(a[i]>>shift)&255]++
			}
		} else {
			for i := 0; i < n; i++ {
				count[(ws.tmp[i]>>shift)&255]++
			}
		}
		var sum uint32
		single := false
		for b := 0; b < 256; b++ {
			c := count[b]
			if int(c) == n {
				single = true
				break
			}
			count[b] = sum
			sum += c
		}
		if single {
			continue
		}
		if !inTmp {
			for i := 0; i < n; i++ {
				x := a[i]
				b := (x >> shift) & 255
				ws.tmp[count[b]] = x
				count[b]++
			}
		} else {
			for i := 0; i < n; i++ {
				x := ws.tmp[i]
				b := (x >> shift) & 255
				a[count[b]] = x
				count[b]++
			}
		}
		inTmp = !inTmp
	}
	if inTmp {
		copy(a, ws.tmp[:n])
	}
}

func msdRadix(a []uint32, shift int, diffMask uint32, ws *workspace) {
	for shift >= 0 && ((diffMask>>shift)&255) == 0 {
		shift -= 8
	}
	n := len(a)
	if shift < 0 || n <= 1 {
		return
	}
	if n <= scratchCap {
		lsdScratchSort(a, diffMask, ws)
		return
	}
	ws.c0 = [256]uint32{}
	ws.c1 = [256]uint32{}
	ws.c2 = [256]uint32{}
	ws.c3 = [256]uint32{}
	i := 0
	for ; i+4 <= n; i += 4 {
		ws.c0[(a[i]>>shift)&255]++
		ws.c1[(a[i+1]>>shift)&255]++
		ws.c2[(a[i+2]>>shift)&255]++
		ws.c3[(a[i+3]>>shift)&255]++
	}
	for ; i < n; i++ {
		ws.c0[(a[i]>>shift)&255]++
	}

	var endPos [256]uint32
	var sum uint32
	for b := 0; b < 256; b++ {
		c := ws.c0[b] + ws.c1[b] + ws.c2[b] + ws.c3[b]
		if int(c) == n {
			msdRadix(a, shift-8, diffMask, ws)
			return
		}
		ws.c0[b] = sum
		sum += c
		endPos[b] = sum
	}

	for b := 0; b < 256; b++ {
		bEnd := endPos[b]
		for ws.c0[b] < bEnd {
			pos := ws.c0[b]
			x := a[pos]
			target := int((x >> shift) & 255)
			if target == b {
				ws.c0[b]++
				continue
			}
			for {
				dst := ws.c0[target]
				ws.c0[target] = dst + 1
				y := a[dst]
				a[dst] = x
				x = y
				target = int((x >> shift) & 255)
				if target == b {
					a[pos] = x
					ws.c0[b]++
					break
				}
			}
		}
	}

	if shift == 0 {
		return
	}
	nextMask := diffMask & ((uint32(1) << shift) - 1)
	prev := uint32(0)
	for b := 0; b < 256; b++ {
		bEnd := endPos[b]
		cnt := bEnd - prev
		if cnt > 1 {
			if cnt <= scratchCap {
				lsdScratchSort(a[prev:bEnd], nextMask, ws)
			} else {
				msdRadix(a[prev:bEnd], shift-8, nextMask, ws)
			}
		}
		prev = bEnd
	}
}

func nexusSort(a []uint32) {
	n := len(a)
	if n <= 1 {
		return
	}
	if n <= 32 {
		smallSort(a)
		return
	}
	first := a[0]
	var diff uint32
	sorted := true
	prev := first
	for i := 1; i < n; i++ {
		cur := a[i]
		diff |= cur ^ first
		if cur < prev {
			sorted = false
		}
		prev = cur
	}
	if sorted || diff == 0 {
		return
	}
	var ws workspace
	if n <= scratchCap {
		lsdScratchSort(a, diff, &ws)
		return
	}
	topShift := 24
	for topShift > 0 && ((diff>>topShift)&255) == 0 {
		topShift -= 8
	}
	msdRadix(a, topShift, diff, &ws)
}

func main() {
	const n = 1000000
	var s uint64 = 1101
	base := make([]uint32, n)
	for i := 0; i < n; i++ {
		s = s*6364136223846793005 + 1442695040888963407
		base[i] = uint32(s >> 32)
	}
	tStd := make([]float64, 7)
	tNex := make([]float64, 7)
	a := make([]uint32, n)
	b := make([]uint32, n)
	for r := 0; r < 7; r++ {
		copy(a, base)
		t0 := time.Now()
		slices.Sort(a)
		tStd[r] = float64(time.Since(t0).Nanoseconds()) / 1e6

		copy(b, base)
		t1 := time.Now()
		nexusSort(b)
		tNex[r] = float64(time.Since(t1).Nanoseconds()) / 1e6

		if !slices.Equal(a, b) {
			panic("mismatch")
		}
	}
	slices.Sort(tStd)
	slices.Sort(tNex)
	fmt.Printf("Go 1.22: slices.Sort=%.3f ms | NexusSort Go=%.3f ms (%.2fx)\n", tStd[3], tNex[3], tStd[3]/tNex[3])
}
