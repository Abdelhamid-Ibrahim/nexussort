import java.util.*;

public class Nexus60 {
    static final int SCRATCH_CAP = 8192;

    static final class Workspace {
        final int[] tmp = new int[SCRATCH_CAP];
        final int[] c0 = new int[256];
        final int[] c1 = new int[256];
        final int[] c2 = new int[256];
        final int[] c3 = new int[256];
    }

    static void smallSort(int[] a, int lo, int n) {
        for (int i = 1; i < n; i++) {
            int x = a[lo + i];
            int j = i;
            while (j > 0 && a[lo + j - 1] > x) {
                a[lo + j] = a[lo + j - 1];
                j--;
            }
            a[lo + j] = x;
        }
    }

    static void lsdScratchSort(int[] a, int lo, int n, int diffMask, Workspace ws) {
        if (n <= 32) { smallSort(a, lo, n); return; }
        if (diffMask == 0) return;
        boolean inTmp = false;
        for (int shift = 0; shift < 32; shift += 8) {
            if (((diffMask >>> shift) & 255) == 0) continue;
            int[] count = new int[256];
            if (!inTmp) {
                for (int i = 0; i < n; i++) count[((a[lo + i] ^ 0x80000000) >>> shift) & 255]++;
            } else {
                for (int i = 0; i < n; i++) count[((ws.tmp[i] ^ 0x80000000) >>> shift) & 255]++;
            }
            int sum = 0;
            boolean single = false;
            for (int b = 0; b < 256; b++) {
                int c = count[b];
                if (c == n) { single = true; break; }
                count[b] = sum;
                sum += c;
            }
            if (single) continue;
            if (!inTmp) {
                for (int i = 0; i < n; i++) {
                    int x = a[lo + i];
                    ws.tmp[count[((x ^ 0x80000000) >>> shift) & 255]++] = x;
                }
            } else {
                for (int i = 0; i < n; i++) {
                    int x = ws.tmp[i];
                    a[lo + count[((x ^ 0x80000000) >>> shift) & 255]++] = x;
                }
            }
            inTmp = !inTmp;
        }
        if (inTmp) System.arraycopy(ws.tmp, 0, a, lo, n);
    }

    static void msdRadix(int[] a, int lo, int n, int shift, int diffMask, Workspace ws) {
        while (shift >= 0 && ((diffMask >>> shift) & 255) == 0) shift -= 8;
        if (shift < 0 || n <= 1) return;
        if (n <= SCRATCH_CAP) { lsdScratchSort(a, lo, n, diffMask, ws); return; }

        Arrays.fill(ws.c0, 0);
        Arrays.fill(ws.c1, 0);
        Arrays.fill(ws.c2, 0);
        Arrays.fill(ws.c3, 0);
        int i = 0;
        for (; i + 4 <= n; i += 4) {
            ws.c0[((a[lo + i] ^ 0x80000000) >>> shift) & 255]++;
            ws.c1[((a[lo + i + 1] ^ 0x80000000) >>> shift) & 255]++;
            ws.c2[((a[lo + i + 2] ^ 0x80000000) >>> shift) & 255]++;
            ws.c3[((a[lo + i + 3] ^ 0x80000000) >>> shift) & 255]++;
        }
        for (; i < n; i++) ws.c0[((a[lo + i] ^ 0x80000000) >>> shift) & 255]++;

        int[] endPos = new int[256];
        int sum = 0;
        for (int b = 0; b < 256; b++) {
            int c = ws.c0[b] + ws.c1[b] + ws.c2[b] + ws.c3[b];
            if (c == n) { msdRadix(a, lo, n, shift - 8, diffMask, ws); return; }
            ws.c0[b] = sum;
            sum += c;
            endPos[b] = sum;
        }

        for (int b = 0; b < 256; b++) {
            int bEnd = endPos[b];
            while (ws.c0[b] < bEnd) {
                int pos = ws.c0[b];
                int x = a[lo + pos];
                int target = ((x ^ 0x80000000) >>> shift) & 255;
                if (target == b) { ws.c0[b]++; continue; }
                while (true) {
                    int dst = ws.c0[target]++;
                    int y = a[lo + dst];
                    a[lo + dst] = x;
                    x = y;
                    target = ((x ^ 0x80000000) >>> shift) & 255;
                    if (target == b) {
                        a[lo + pos] = x;
                        ws.c0[b]++;
                        break;
                    }
                }
            }
        }

        if (shift == 0) return;
        int nextMask = diffMask & ((1 << shift) - 1);
        int prev = 0;
        for (int b = 0; b < 256; b++) {
            int bEnd = endPos[b];
            int cnt = bEnd - prev;
            if (cnt > 1) {
                if (cnt <= SCRATCH_CAP) lsdScratchSort(a, lo + prev, cnt, nextMask, ws);
                else msdRadix(a, lo + prev, cnt, shift - 8, nextMask, ws);
            }
            prev = bEnd;
        }
    }

    static void sort(int[] a) {
        int n = a.length;
        if (n <= 1) return;
        if (n <= 32) { smallSort(a, 0, n); return; }
        int first = a[0] ^ 0x80000000;
        int diff = 0;
        boolean sorted = true;
        int prev = a[0];
        for (int i = 1; i < n; i++) {
            int cur = a[i];
            diff |= (cur ^ 0x80000000) ^ first;
            if (cur < prev) sorted = false;
            prev = cur;
        }
        if (sorted || diff == 0) return;
        Workspace ws = new Workspace();
        if (n <= SCRATCH_CAP) { lsdScratchSort(a, 0, n, diff, ws); return; }
        int topShift = 24;
        while (topShift > 0 && ((diff >>> topShift) & 255) == 0) topShift -= 8;
        msdRadix(a, 0, n, topShift, diff, ws);
    }

    public static void main(String[] args) {
        int n = 1000000;
        long s = 1101L;
        int[] base = new int[n];
        for (int i = 0; i < n; i++) {
            s = s * 6364136223846793005L + 1442695040888963407L;
            base[i] = (int)(s >>> 32);
        }
        double[] tStd = new double[7], tNex = new double[7];
        for (int r = 0; r < 7; r++) {
            int[] a = base.clone();
            long t0 = System.nanoTime();
            Arrays.sort(a);
            tStd[r] = (System.nanoTime() - t0) / 1e6;

            int[] b = base.clone();
            long t1 = System.nanoTime();
            sort(b);
            tNex[r] = (System.nanoTime() - t1) / 1e6;

            if (!Arrays.equals(a, b)) throw new RuntimeException("mismatch");
        }
        Arrays.sort(tStd); Arrays.sort(tNex);
        System.out.printf("Java 17: Arrays.sort=%.3f ms | NexusSort Java=%.3f ms (%.2fx)%n",
                          tStd[3], tNex[3], tStd[3] / tNex[3]);
    }
}
