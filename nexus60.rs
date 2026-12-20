use std::time::Instant;

const SCRATCH_BYTES: usize = 32768;

pub trait NexusKey: Copy + PartialOrd {
    const BITS: usize;
    fn encode(self) -> u64;
}

impl NexusKey for u32 {
    const BITS: usize = 32;
    #[inline(always)]
    fn encode(self) -> u64 { self as u64 }
}

impl NexusKey for u64 {
    const BITS: usize = 64;
    #[inline(always)]
    fn encode(self) -> u64 { self }
}

impl NexusKey for i32 {
    const BITS: usize = 32;
    #[inline(always)]
    fn encode(self) -> u64 { ((self as u32) ^ (1u32 << 31)) as u64 }
}

impl NexusKey for i64 {
    const BITS: usize = 64;
    #[inline(always)]
    fn encode(self) -> u64 { (self as u64) ^ (1u64 << 63) }
}

impl NexusKey for f32 {
    const BITS: usize = 32;
    #[inline(always)]
    fn encode(self) -> u64 {
        let u = self.to_bits();
        let mask = 0u32.wrapping_sub(u >> 31) | (1u32 << 31);
        (u ^ mask) as u64
    }
}

impl NexusKey for f64 {
    const BITS: usize = 64;
    #[inline(always)]
    fn encode(self) -> u64 {
        let u = self.to_bits();
        let mask = 0u64.wrapping_sub(u >> 63) | (1u64 << 63);
        u ^ mask
    }
}

#[inline(always)]
fn cswap<T: Copy + PartialOrd>(a: &mut [T], i: usize, j: usize) {
    if a[j] < a[i] {
        a.swap(i, j);
    }
}

#[inline]
fn small_sort<T: Copy + PartialOrd>(a: &mut [T]) {
    let n = a.len();
    if n <= 1 { return; }
    if n == 2 { cswap(a, 0, 1); return; }
    if n == 3 { cswap(a, 0, 1); cswap(a, 1, 2); cswap(a, 0, 1); return; }
    if n == 4 {
        cswap(a, 0, 1); cswap(a, 2, 3);
        cswap(a, 0, 2); cswap(a, 1, 3);
        cswap(a, 1, 2);
        return;
    }
    for i in 1..n {
        let x = a[i];
        let mut j = i;
        while j > 0 && x < a[j - 1] {
            a[j] = a[j - 1];
            j -= 1;
        }
        a[j] = x;
    }
}

struct Workspace<T: Copy> {
    tmp: Vec<T>, // Pre-allocated once per sort (<= 32 KiB) to avoid large generic array stack limits
    c0: [usize; 256],
    c1: [usize; 256],
    c2: [usize; 256],
    c3: [usize; 256],
}

impl<T: Copy> Workspace<T> {
    #[inline(always)]
    fn cap(&self) -> usize {
        self.tmp.len()
    }
}

impl<T: Copy + Default> Workspace<T> {
    fn new() -> Self {
        let cap = SCRATCH_BYTES / std::mem::size_of::<T>();
        Self {
            tmp: vec![T::default(); cap],
            c0: [0; 256],
            c1: [0; 256],
            c2: [0; 256],
            c3: [0; 256],
        }
    }
}

fn lsd_scratch_sort<T: NexusKey>(a: &mut [T], diff_mask: u64, ws: &mut Workspace<T>) {
    let n = a.len();
    if n <= 32 {
        small_sort(a);
        return;
    }
    if diff_mask == 0 { return; }

    let mut in_tmp = false;
    let mut shift = 0usize;
    while shift < T::BITS {
        if ((diff_mask >> shift) & 255) == 0 {
            shift += 8;
            continue;
        }
        ws.c0.fill(0);
        if !in_tmp {
            for &x in a.iter() {
                ws.c0[((x.encode() >> shift) & 255) as usize] += 1;
            }
        } else {
            for &x in ws.tmp[..n].iter() {
                ws.c0[((x.encode() >> shift) & 255) as usize] += 1;
            }
        }

        let mut sum = 0usize;
        let mut single = false;
        for b in 0..256 {
            let c = ws.c0[b];
            if c == n {
                single = true;
                break;
            }
            ws.c0[b] = sum;
            sum += c;
        }
        if single {
            shift += 8;
            continue;
        }

        if !in_tmp {
            for &x in a.iter() {
                let b = ((x.encode() >> shift) & 255) as usize;
                let dst = ws.c0[b];
                ws.c0[b] = dst + 1;
                ws.tmp[dst] = x;
            }
        } else {
            for &x in ws.tmp[..n].iter() {
                let b = ((x.encode() >> shift) & 255) as usize;
                let dst = ws.c0[b];
                ws.c0[b] = dst + 1;
                a[dst] = x;
            }
        }
        in_tmp = !in_tmp;
        shift += 8;
    }

    if in_tmp {
        a.copy_from_slice(&ws.tmp[..n]);
    }
}

fn msd_radix<T: NexusKey>(a: &mut [T], mut shift: isize, diff_mask: u64, ws: &mut Workspace<T>) {
    while shift >= 0 && ((diff_mask >> (shift as usize)) & 255) == 0 {
        shift -= 8;
    }
    let n = a.len();
    if shift < 0 || n <= 1 { return; }
    if n <= ws.cap() {
        lsd_scratch_sort(a, diff_mask, ws);
        return;
    }

    let sh = shift as usize;
    ws.c0.fill(0);
    ws.c1.fill(0);
    ws.c2.fill(0);
    ws.c3.fill(0);

    let mut i = 0usize;
    while i + 4 <= n {
        ws.c0[((a[i].encode() >> sh) & 255) as usize] += 1;
        ws.c1[((a[i + 1].encode() >> sh) & 255) as usize] += 1;
        ws.c2[((a[i + 2].encode() >> sh) & 255) as usize] += 1;
        ws.c3[((a[i + 3].encode() >> sh) & 255) as usize] += 1;
        i += 4;
    }
    while i < n {
        ws.c0[((a[i].encode() >> sh) & 255) as usize] += 1;
        i += 1;
    }

    let mut end_pos = [0usize; 256];
    let mut sum = 0usize;
    for b in 0..256 {
        let c = ws.c0[b] + ws.c1[b] + ws.c2[b] + ws.c3[b];
        if c == n {
            msd_radix(a, shift - 8, diff_mask, ws);
            return;
        }
        ws.c0[b] = sum;
        sum += c;
        end_pos[b] = sum;
    }

    for b in 0..256 {
        let b_end = end_pos[b];
        while ws.c0[b] < b_end {
            let pos = ws.c0[b];
            let mut x = a[pos];
            let mut target = ((x.encode() >> sh) & 255) as usize;
            if target == b {
                ws.c0[b] += 1;
                continue;
            }
            loop {
                let dst = ws.c0[target];
                ws.c0[target] = dst + 1;
                let y = a[dst];
                a[dst] = x;
                x = y;
                target = ((x.encode() >> sh) & 255) as usize;
                if target == b {
                    a[pos] = x;
                    ws.c0[b] += 1;
                    break;
                }
            }
        }
    }

    if shift == 0 { return; }

    let next_mask = if sh == 0 { 0 } else { diff_mask & ((1u64 << sh) - 1) };
    let mut prev = 0usize;
    for b in 0..256 {
        let b_end = end_pos[b];
        let cnt = b_end - prev;
        if cnt > 1 {
            if cnt <= ws.cap() {
                lsd_scratch_sort(&mut a[prev..b_end], next_mask, ws);
            } else {
                msd_radix(&mut a[prev..b_end], shift - 8, next_mask, ws);
            }
        }
        prev = b_end;
    }
}

pub fn sort<T: NexusKey + Default>(a: &mut [T]) {
    let n = a.len();
    if n <= 1 { return; }
    if n <= 32 {
        small_sort(a);
        return;
    }

    let first = a[0].encode();
    let mut diff = 0u64;
    let mut sorted = true;
    let mut prev = a[0];
    for &cur in &a[1..] {
        diff |= cur.encode() ^ first;
        sorted &= !(cur < prev);
        prev = cur;
    }
    if sorted || diff == 0 { return; }

    let mut ws = Workspace::<T>::new();
    if n <= ws.cap() {
        lsd_scratch_sort(a, diff, &mut ws);
        return;
    }

    let mut top_shift = (T::BITS as isize) - 8;
    while top_shift > 0 && ((diff >> (top_shift as usize)) & 255) == 0 {
        top_shift -= 8;
    }
    msd_radix(a, top_shift, diff, &mut ws);
}

#[cfg(test)]
mod tests {
    use super::*;

    fn lcg(state: &mut u64) -> u64 {
        *state = state.wrapping_mul(6364136223846793005).wrapping_add(1442695040888963407);
        *state
    }

    #[test]
    fn test_all_types() {
        let mut s = 6060u64;
        for &n in &[0usize, 1, 2, 4, 32, 33, 4096, 8192, 8193, 50000] {
            let mut v32: Vec<u32> = (0..n).map(|_| (lcg(&mut s) >> 32) as u32).collect();
            let mut ref32 = v32.clone();
            ref32.sort_unstable();
            sort(&mut v32);
            assert_eq!(v32, ref32);

            let mut v64: Vec<u64> = (0..n).map(|_| lcg(&mut s)).collect();
            let mut ref64 = v64.clone();
            ref64.sort_unstable();
            sort(&mut v64);
            assert_eq!(v64, ref64);

            let mut vi32: Vec<i32> = (0..n).map(|_| (lcg(&mut s) >> 32) as i32).collect();
            let mut refi32 = vi32.clone();
            refi32.sort_unstable();
            sort(&mut vi32);
            assert_eq!(vi32, refi32);

            let mut vf64: Vec<f64> = (0..n).map(|_| ((lcg(&mut s) as i64) as f64) * 1e-9).collect();
            let mut reff64 = vf64.clone();
            reff64.sort_by(|a, b| a.partial_cmp(b).unwrap());
            sort(&mut vf64);
            assert_eq!(vf64, reff64);
        }
    }
}

fn main() {
    let n = 1_000_000usize;
    let mut s = 1101u64;
    let mut next_u64 = || {
        s = s.wrapping_mul(6364136223846793005).wrapping_add(1442695040888963407);
        s
    };

    let base32: Vec<u32> = (0..n).map(|_| (next_u64() >> 32) as u32).collect();
    let base64: Vec<u64> = (0..n).map(|_| next_u64()).collect();

    let mut t_std32 = Vec::new();
    let mut t_nex32 = Vec::new();
    let mut t_std64 = Vec::new();
    let mut t_nex64 = Vec::new();

    for _ in 0..7 {
        let mut a = base32.clone();
        let t0 = Instant::now();
        a.sort_unstable();
        t_std32.push(t0.elapsed().as_secs_f64() * 1000.0);

        let mut b = base32.clone();
        let t1 = Instant::now();
        sort(&mut b);
        t_nex32.push(t1.elapsed().as_secs_f64() * 1000.0);
        assert_eq!(a, b);

        let mut c = base64.clone();
        let t2 = Instant::now();
        c.sort_unstable();
        t_std64.push(t2.elapsed().as_secs_f64() * 1000.0);

        let mut d = base64.clone();
        let t3 = Instant::now();
        sort(&mut d);
        t_nex64.push(t3.elapsed().as_secs_f64() * 1000.0);
        assert_eq!(c, d);
    }

    t_std32.sort_by(|a, b| a.partial_cmp(b).unwrap());
    t_nex32.sort_by(|a, b| a.partial_cmp(b).unwrap());
    t_std64.sort_by(|a, b| a.partial_cmp(b).unwrap());
    t_nex64.sort_by(|a, b| a.partial_cmp(b).unwrap());

    println!("Rust sort_unstable u32: {:.3} ms | NexusSort Rust u32: {:.3} ms ({:.2}x)",
             t_std32[3], t_nex32[3], t_std32[3] / t_nex32[3]);
    println!("Rust sort_unstable u64: {:.3} ms | NexusSort Rust u64: {:.3} ms ({:.2}x)",
             t_std64[3], t_nex64[3], t_std64[3] / t_nex64[3]);
}
