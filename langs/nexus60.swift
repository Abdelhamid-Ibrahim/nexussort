import Foundation

let SCRATCH_CAP = 8192

final class Workspace {
    var tmp = [UInt32](repeating: 0, count: SCRATCH_CAP)
    var c0 = [Int](repeating: 0, count: 256)
    var c1 = [Int](repeating: 0, count: 256)
    var c2 = [Int](repeating: 0, count: 256)
    var c3 = [Int](repeating: 0, count: 256)
}

@inline(__always)
func smallSort(_ a: UnsafeMutablePointer<UInt32>, _ n: Int) {
    for i in 1..<n {
        let x = a[i]
        var j = i
        while j > 0 && a[j - 1] > x {
            a[j] = a[j - 1]
            j -= 1
        }
        a[j] = x
    }
}

func lsdScratchSort(_ a: UnsafeMutablePointer<UInt32>, _ n: Int, _ diffMask: UInt32, _ ws: Workspace) {
    if n <= 32 { smallSort(a, n); return }
    if diffMask == 0 { return }
    ws.tmp.withUnsafeMutableBufferPointer { tmpBuf in
        let tmp = tmpBuf.baseAddress!
        var inTmp = false
        var shift = 0
        while shift < 32 {
            if ((diffMask >> shift) & 255) == 0 { shift += 8; continue }
            var count = [Int](repeating: 0, count: 256)
            let src = inTmp ? tmp : a
            let dst = inTmp ? a : tmp
            for i in 0..<n {
                count[Int((src[i] >> shift) & 255)] += 1
            }
            var sum = 0
            var single = false
            for b in 0..<256 {
                let c = count[b]
                if c == n { single = true; break }
                count[b] = sum
                sum += c
            }
            if single { shift += 8; continue }
            for i in 0..<n {
                let x = src[i]
                let b = Int((x >> shift) & 255)
                let p = count[b]
                count[b] = p + 1
                dst[p] = x
            }
            inTmp = !inTmp
            shift += 8
        }
        if inTmp {
            a.update(from: tmp, count: n)
        }
    }
}

func msdRadix(_ a: UnsafeMutablePointer<UInt32>, _ n: Int, _ shiftIn: Int, _ diffMask: UInt32, _ ws: Workspace) {
    var shift = shiftIn
    while shift >= 0 && ((diffMask >> shift) & 255) == 0 { shift -= 8 }
    if shift < 0 || n <= 1 { return }
    if n <= SCRATCH_CAP { lsdScratchSort(a, n, diffMask, ws); return }

    for b in 0..<256 { ws.c0[b] = 0; ws.c1[b] = 0; ws.c2[b] = 0; ws.c3[b] = 0 }
    var i = 0
    while i + 4 <= n {
        ws.c0[Int((a[i] >> shift) & 255)] += 1
        ws.c1[Int((a[i + 1] >> shift) & 255)] += 1
        ws.c2[Int((a[i + 2] >> shift) & 255)] += 1
        ws.c3[Int((a[i + 3] >> shift) & 255)] += 1
        i += 4
    }
    while i < n {
        ws.c0[Int((a[i] >> shift) & 255)] += 1
        i += 1
    }

    var endPos = [Int](repeating: 0, count: 256)
    var sum = 0
    for b in 0..<256 {
        let c = ws.c0[b] + ws.c1[b] + ws.c2[b] + ws.c3[b]
        if c == n { msdRadix(a, n, shift - 8, diffMask, ws); return }
        ws.c0[b] = sum
        sum += c
        endPos[b] = sum
    }

    for b in 0..<256 {
        let bEnd = endPos[b]
        while ws.c0[b] < bEnd {
            let pos = ws.c0[b]
            var x = a[pos]
            var target = Int((x >> shift) & 255)
            if target == b { ws.c0[b] += 1; continue }
            while true {
                let dst = ws.c0[target]
                ws.c0[target] = dst + 1
                let y = a[dst]
                a[dst] = x
                x = y
                target = Int((x >> shift) & 255)
                if target == b {
                    a[pos] = x
                    ws.c0[b] += 1
                    break
                }
            }
        }
    }

    if shift == 0 { return }
    let nextMask = diffMask & ((UInt32(1) << shift) - 1)
    var prev = 0
    for b in 0..<256 {
        let bEnd = endPos[b]
        let cnt = bEnd - prev
        if cnt > 1 {
            if cnt <= SCRATCH_CAP {
                lsdScratchSort(a + prev, cnt, nextMask, ws)
            } else {
                msdRadix(a + prev, cnt, shift - 8, nextMask, ws)
            }
        }
        prev = bEnd
    }
}

func nexusSort(_ arr: inout [UInt32]) {
    let n = arr.count
    if n <= 1 { return }
    arr.withUnsafeMutableBufferPointer { buf in
        let a = buf.baseAddress!
        if n <= 32 { smallSort(a, n); return }
        let first = a[0]
        var diff: UInt32 = 0
        var sorted = true
        var prev = first
        for i in 1..<n {
            let cur = a[i]
            diff |= cur ^ first
            if cur < prev { sorted = false }
            prev = cur
        }
        if sorted || diff == 0 { return }
        let ws = Workspace()
        if n <= SCRATCH_CAP { lsdScratchSort(a, n, diff, ws); return }
        var topShift = 24
        while topShift > 0 && ((diff >> topShift) & 255) == 0 { topShift -= 8 }
        msdRadix(a, n, topShift, diff, ws)
    }
}

let n = 1_000_000
var s: UInt64 = 1101
let base: [UInt32] = (0..<n).map { _ in
    s = s &* 6364136223846793005 &+ 1442695040888963407
    return UInt32(s >> 32)
}
var tStd: [Double] = [], tNex: [Double] = []
for _ in 0..<7 {
    var a = base
    let st0 = DispatchTime.now().uptimeNanoseconds
    a.sort()
    tStd.append(Double(DispatchTime.now().uptimeNanoseconds - st0) / 1e6)

    var b = base
    let st1 = DispatchTime.now().uptimeNanoseconds
    nexusSort(&b)
    tNex.append(Double(DispatchTime.now().uptimeNanoseconds - st1) / 1e6)

    if a != b { fatalError("mismatch") }
}
tStd.sort(); tNex.sort()
print(String(format: "Swift: Array.sort=%.3f ms | NexusSort Swift=%.3f ms (%.2fx)", tStd[3], tNex[3], tStd[3] / tNex[3]))
