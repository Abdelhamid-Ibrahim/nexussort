const SCRATCH_CAP = 8192;

class Workspace {
    constructor() {
        this.tmp = new Uint32Array(SCRATCH_CAP);
        this.c0 = new Uint32Array(256);
        this.c1 = new Uint32Array(256);
        this.c2 = new Uint32Array(256);
        this.c3 = new Uint32Array(256);
    }
}

function smallSort(a, lo, n) {
    for (let i = 1; i < n; i++) {
        const x = a[lo + i];
        let j = i;
        while (j > 0 && a[lo + j - 1] > x) {
            a[lo + j] = a[lo + j - 1];
            j--;
        }
        a[lo + j] = x;
    }
}

function lsdScratchSort(a, lo, n, diffMask, ws) {
    if (n <= 32) { smallSort(a, lo, n); return; }
    if (diffMask === 0) return;
    let inTmp = false;
    const tmp = ws.tmp;
    const count = ws.c0;
    for (let shift = 0; shift < 32; shift += 8) {
        if (((diffMask >>> shift) & 255) === 0) continue;
        count.fill(0);
        if (!inTmp) {
            for (let i = 0; i < n; i++) count[(a[lo + i] >>> shift) & 255]++;
        } else {
            for (let i = 0; i < n; i++) count[(tmp[i] >>> shift) & 255]++;
        }
        let sum = 0, single = false;
        for (let b = 0; b < 256; b++) {
            const c = count[b];
            if (c === n) { single = true; break; }
            count[b] = sum;
            sum += c;
        }
        if (single) continue;
        if (!inTmp) {
            for (let i = 0; i < n; i++) {
                const x = a[lo + i];
                tmp[count[(x >>> shift) & 255]++] = x;
            }
        } else {
            for (let i = 0; i < n; i++) {
                const x = tmp[i];
                a[lo + count[(x >>> shift) & 255]++] = x;
            }
        }
        inTmp = !inTmp;
    }
    if (inTmp) a.set(tmp.subarray(0, n), lo);
}

function msdRadix(a, lo, n, shift, diffMask, ws) {
    while (shift >= 0 && ((diffMask >>> shift) & 255) === 0) shift -= 8;
    if (shift < 0 || n <= 1) return;
    if (n <= SCRATCH_CAP) { lsdScratchSort(a, lo, n, diffMask, ws); return; }

    const { c0, c1, c2, c3 } = ws;
    c0.fill(0); c1.fill(0); c2.fill(0); c3.fill(0);
    let i = 0;
    for (; i + 4 <= n; i += 4) {
        c0[(a[lo + i] >>> shift) & 255]++;
        c1[(a[lo + i + 1] >>> shift) & 255]++;
        c2[(a[lo + i + 2] >>> shift) & 255]++;
        c3[(a[lo + i + 3] >>> shift) & 255]++;
    }
    for (; i < n; i++) c0[(a[lo + i] >>> shift) & 255]++;

    const endPos = new Uint32Array(256);
    let sum = 0;
    for (let b = 0; b < 256; b++) {
        const c = c0[b] + c1[b] + c2[b] + c3[b];
        if (c === n) { msdRadix(a, lo, n, shift - 8, diffMask, ws); return; }
        c0[b] = sum;
        sum += c;
        endPos[b] = sum;
    }

    for (let b = 0; b < 256; b++) {
        const bEnd = endPos[b];
        while (c0[b] < bEnd) {
            const pos = c0[b];
            let x = a[lo + pos];
            let target = (x >>> shift) & 255;
            if (target === b) { c0[b]++; continue; }
            while (true) {
                const dst = c0[target]++;
                const y = a[lo + dst];
                a[lo + dst] = x;
                x = y;
                target = (x >>> shift) & 255;
                if (target === b) {
                    a[lo + pos] = x;
                    c0[b]++;
                    break;
                }
            }
        }
    }

    if (shift === 0) return;
    const nextMask = (diffMask & ((1 << shift) - 1)) >>> 0;
    let prev = 0;
    for (let b = 0; b < 256; b++) {
        const bEnd = endPos[b];
        const cnt = bEnd - prev;
        if (cnt > 1) {
            if (cnt <= SCRATCH_CAP) lsdScratchSort(a, lo + prev, cnt, nextMask, ws);
            else msdRadix(a, lo + prev, cnt, shift - 8, nextMask, ws);
        }
        prev = bEnd;
    }
}

function nexusSort(a) {
    const n = a.length;
    if (n <= 1) return;
    if (n <= 32) { smallSort(a, 0, n); return; }
    const first = a[0];
    let diff = 0, sorted = true, prev = first;
    for (let i = 1; i < n; i++) {
        const cur = a[i];
        diff |= (cur ^ first);
        if (cur < prev) sorted = false;
        prev = cur;
    }
    diff >>>= 0;
    if (sorted || diff === 0) return;
    const ws = new Workspace();
    if (n <= SCRATCH_CAP) { lsdScratchSort(a, 0, n, diff, ws); return; }
    let topShift = 24;
    while (topShift > 0 && ((diff >>> topShift) & 255) === 0) topShift -= 8;
    msdRadix(a, 0, n, topShift, diff, ws);
}

const n = 1000000;
let s = 1101n;
const mask = (1n << 64n) - 1n;
const base = new Uint32Array(n);
for (let i = 0; i < n; i++) {
    s = (s * 6364136223846793005n + 1442695040888963407n) & mask;
    base[i] = Number(s >> 32n);
}

const tStd = [], tNex = [];
for (let r = 0; r < 5; r++) {
    const a = new Uint32Array(base);
    const t0 = performance.now();
    a.sort();
    tStd.push(performance.now() - t0);

    const b = new Uint32Array(base);
    const t1 = performance.now();
    nexusSort(b);
    tNex.push(performance.now() - t1);

    for (let i = 0; i < n; i++) if (a[i] !== b[i]) throw new Error("mismatch");
}
tStd.sort((x, y) => x - y);
tNex.sort((x, y) => x - y);
console.log(`Uint32Array.sort=${tStd[2].toFixed(3)} ms | NexusSort=${tNex[2].toFixed(3)} ms (${(tStd[2] / tNex[2]).toFixed(2)}x)`);
