import time

SCRATCH_CAP = 8192


def small_sort(a, lo, n):
    for i in range(1, n):
        x = a[lo + i]
        j = i
        while j > 0 and a[lo + j - 1] > x:
            a[lo + j] = a[lo + j - 1]
            j -= 1
        a[lo + j] = x


def lsd_scratch_sort(a, lo, n, diff_mask, tmp):
    if n <= 32:
        small_sort(a, lo, n)
        return
    if diff_mask == 0:
        return
    in_tmp = False
    for shift in (0, 8, 16, 24):
        if ((diff_mask >> shift) & 255) == 0:
            continue
        count = [0] * 256
        src = tmp if in_tmp else a
        off = 0 if in_tmp else lo
        for i in range(off, off + n):
            count[(src[i] >> shift) & 255] += 1
        total = 0
        single = False
        for b in range(256):
            c = count[b]
            if c == n:
                single = True
                break
            count[b] = total
            total += c
        if single:
            continue
        if not in_tmp:
            for i in range(lo, lo + n):
                x = a[i]
                b = (x >> shift) & 255
                tmp[count[b]] = x
                count[b] += 1
        else:
            for i in range(n):
                x = tmp[i]
                b = (x >> shift) & 255
                a[lo + count[b]] = x
                count[b] += 1
        in_tmp = not in_tmp
    if in_tmp:
        a[lo:lo + n] = tmp[:n]


def msd_radix(a, lo, n, shift, diff_mask, tmp):
    while shift >= 0 and ((diff_mask >> shift) & 255) == 0:
        shift -= 8
    if shift < 0 or n <= 1:
        return
    if n <= SCRATCH_CAP:
        lsd_scratch_sort(a, lo, n, diff_mask, tmp)
        return
    count = [0] * 256
    for i in range(lo, lo + n):
        count[(a[i] >> shift) & 255] += 1
    cursor = [0] * 256
    end_pos = [0] * 256
    total = 0
    for b in range(256):
        c = count[b]
        if c == n:
            msd_radix(a, lo, n, shift - 8, diff_mask, tmp)
            return
        cursor[b] = total
        total += c
        end_pos[b] = total

    for b in range(256):
        b_end = end_pos[b]
        while cursor[b] < b_end:
            pos = cursor[b]
            x = a[lo + pos]
            target = (x >> shift) & 255
            if target == b:
                cursor[b] += 1
                continue
            while True:
                dst = cursor[target]
                cursor[target] = dst + 1
                y = a[lo + dst]
                a[lo + dst] = x
                x = y
                target = (x >> shift) & 255
                if target == b:
                    a[lo + pos] = x
                    cursor[b] += 1
                    break

    if shift == 0:
        return
    next_mask = diff_mask & ((1 << shift) - 1)
    prev = 0
    for b in range(256):
        b_end = end_pos[b]
        cnt = b_end - prev
        if cnt > 1:
            if cnt <= SCRATCH_CAP:
                lsd_scratch_sort(a, lo + prev, cnt, next_mask, tmp)
            else:
                msd_radix(a, lo + prev, cnt, shift - 8, next_mask, tmp)
        prev = b_end


def nexus_sort(a):
    n = len(a)
    if n <= 1:
        return
    if n <= 32:
        small_sort(a, 0, n)
        return
    first = a[0]
    diff = 0
    sorted_flag = True
    prev = first
    for i in range(1, n):
        cur = a[i]
        diff |= cur ^ first
        if cur < prev:
            sorted_flag = False
        prev = cur
    if sorted_flag or diff == 0:
        return
    tmp = [0] * SCRATCH_CAP
    if n <= SCRATCH_CAP:
        lsd_scratch_sort(a, 0, n, diff, tmp)
        return
    top_shift = 24
    while top_shift > 0 and ((diff >> top_shift) & 255) == 0:
        top_shift -= 8
    msd_radix(a, 0, n, top_shift, diff, tmp)


n = 1_000_000
s = 1101
mask = (1 << 64) - 1
base = []
for _ in range(n):
    s = (s * 6364136223846793005 + 1442695040888963407) & mask
    base.append(s >> 32)

t_std, t_nex = [], []
for _ in range(3):
    a = base.copy()
    t0 = time.perf_counter()
    a.sort()
    t_std.append((time.perf_counter() - t0) * 1000.0)

    b = base.copy()
    t1 = time.perf_counter()
    nexus_sort(b)
    t_nex.append((time.perf_counter() - t1) * 1000.0)
    assert a == b

t_std.sort()
t_nex.sort()
print(f"Python 3: list.sort={t_std[1]:.3f} ms | NexusSort Python={t_nex[1]:.3f} ms ({t_std[1]/t_nex[1]:.2f}x)")
