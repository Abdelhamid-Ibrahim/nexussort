SCRATCH_CAP = 8192

def small_sort(a, lo, n)
  i = 1
  while i < n
    x = a[lo + i]
    j = i
    while j > 0 && a[lo + j - 1] > x
      a[lo + j] = a[lo + j - 1]
      j -= 1
    end
    a[lo + j] = x
    i += 1
  end
end

def lsd_scratch_sort(a, lo, n, diff_mask, tmp)
  if n <= 32
    small_sort(a, lo, n)
    return
  end
  return if diff_mask == 0
  in_tmp = false
  [0, 8, 16, 24].each do |shift|
    next if ((diff_mask >> shift) & 255) == 0
    count = Array.new(256, 0)
    if !in_tmp
      i = lo; fin = lo + n
      while i < fin
        count[(a[i] >> shift) & 255] += 1
        i += 1
      end
    else
      i = 0
      while i < n
        count[(tmp[i] >> shift) & 255] += 1
        i += 1
      end
    end
    sum = 0; single = false
    b = 0
    while b < 256
      c = count[b]
      if c == n; single = true; break; end
      count[b] = sum
      sum += c
      b += 1
    end
    next if single
    if !in_tmp
      i = lo; fin = lo + n
      while i < fin
        x = a[i]
        idx = (x >> shift) & 255
        tmp[count[idx]] = x
        count[idx] += 1
        i += 1
      end
    else
      i = 0
      while i < n
        x = tmp[i]
        idx = (x >> shift) & 255
        a[lo + count[idx]] = x
        count[idx] += 1
        i += 1
      end
    end
    in_tmp = !in_tmp
  end
  a[lo, n] = tmp[0, n] if in_tmp
end

def msd_radix(a, lo, n, shift, diff_mask, tmp)
  shift -= 8 while shift >= 0 && ((diff_mask >> shift) & 255) == 0
  return if shift < 0 || n <= 1
  if n <= SCRATCH_CAP
    lsd_scratch_sort(a, lo, n, diff_mask, tmp)
    return
  end
  count = Array.new(256, 0)
  i = lo; fin = lo + n
  while i < fin
    count[(a[i] >> shift) & 255] += 1
    i += 1
  end
  cursor = Array.new(256, 0)
  end_pos = Array.new(256, 0)
  sum = 0; b = 0
  while b < 256
    c = count[b]
    if c == n
      msd_radix(a, lo, n, shift - 8, diff_mask, tmp)
      return
    end
    cursor[b] = sum
    sum += c
    end_pos[b] = sum
    b += 1
  end
  b = 0
  while b < 256
    b_end = end_pos[b]
    while cursor[b] < b_end
      pos = cursor[b]
      x = a[lo + pos]
      target = (x >> shift) & 255
      if target == b
        cursor[b] += 1
        next
      end
      loop do
        dst = cursor[target]
        cursor[target] = dst + 1
        y = a[lo + dst]
        a[lo + dst] = x
        x = y
        target = (x >> shift) & 255
        if target == b
          a[lo + pos] = x
          cursor[b] += 1
          break
        end
      end
    end
    b += 1
  end
  return if shift == 0
  next_mask = diff_mask & ((1 << shift) - 1)
  prev = 0; b = 0
  while b < 256
    b_end = end_pos[b]
    cnt = b_end - prev
    if cnt > 1
      if cnt <= SCRATCH_CAP
        lsd_scratch_sort(a, lo + prev, cnt, next_mask, tmp)
      else
        msd_radix(a, lo + prev, cnt, shift - 8, next_mask, tmp)
      end
    end
    prev = b_end
    b += 1
  end
end

def nexus_sort(a)
  n = a.length
  return if n <= 1
  if n <= 32; small_sort(a, 0, n); return; end
  first = a[0]; diff = 0; sorted = true; prev = first
  i = 1
  while i < n
    cur = a[i]
    diff |= cur ^ first
    sorted = false if cur < prev
    prev = cur
    i += 1
  end
  return if sorted || diff == 0
  tmp = Array.new(SCRATCH_CAP, 0)
  if n <= SCRATCH_CAP; lsd_scratch_sort(a, 0, n, diff, tmp); return; end
  top_shift = 24
  top_shift -= 8 while top_shift > 0 && ((diff >> top_shift) & 255) == 0
  msd_radix(a, 0, n, top_shift, diff, tmp)
end

n = 1_000_000
s = 1101
mask = (1 << 64) - 1
base = Array.new(n) { s = (s * 6364136223846793005 + 1442695040888963407) & mask; s >> 32 }

t_std = []; t_nex = []
3.times do
  a = base.dup
  t0 = Process.clock_gettime(Process::CLOCK_MONOTONIC)
  a.sort!
  t_std << (Process.clock_gettime(Process::CLOCK_MONOTONIC) - t0) * 1000.0

  b = base.dup
  t1 = Process.clock_gettime(Process::CLOCK_MONOTONIC)
  nexus_sort(b)
  t_nex << (Process.clock_gettime(Process::CLOCK_MONOTONIC) - t1) * 1000.0
  raise "mismatch" unless a == b
end
t_std.sort!; t_nex.sort!
puts format("Ruby: Array#sort!=%.3f ms | NexusSort Ruby=%.3f ms (%.2fx)", t_std[1], t_nex[1], t_std[1] / t_nex[1])
