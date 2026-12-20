use strict;
use warnings;
use Time::HiRes qw(time);

my $SCRATCH_CAP = 8192;

sub small_sort {
    my ($a, $lo, $n) = @_;
    for (my $i = 1; $i < $n; $i++) {
        my $x = $a->[$lo + $i];
        my $j = $i;
        while ($j > 0 && $a->[$lo + $j - 1] > $x) {
            $a->[$lo + $j] = $a->[$lo + $j - 1];
            $j--;
        }
        $a->[$lo + $j] = $x;
    }
}

sub lsd_scratch_sort {
    my ($a, $lo, $n, $diff_mask, $tmp) = @_;
    if ($n <= 32) { small_sort($a, $lo, $n); return; }
    return if $diff_mask == 0;
    my $in_tmp = 0;
    for my $shift (0, 8, 16, 24) {
        next if (($diff_mask >> $shift) & 255) == 0;
        my @count = (0) x 256;
        if (!$in_tmp) {
            for (my $i = $lo; $i < $lo + $n; $i++) { $count[($a->[$i] >> $shift) & 255]++; }
        } else {
            for (my $i = 0; $i < $n; $i++) { $count[($tmp->[$i] >> $shift) & 255]++; }
        }
        my $sum = 0; my $single = 0;
        for (my $b = 0; $b < 256; $b++) {
            my $c = $count[$b];
            if ($c == $n) { $single = 1; last; }
            $count[$b] = $sum;
            $sum += $c;
        }
        next if $single;
        if (!$in_tmp) {
            for (my $i = $lo; $i < $lo + $n; $i++) {
                my $x = $a->[$i];
                $tmp->[$count[($x >> $shift) & 255]++] = $x;
            }
        } else {
            for (my $i = 0; $i < $n; $i++) {
                my $x = $tmp->[$i];
                $a->[$lo + $count[($x >> $shift) & 255]++] = $x;
            }
        }
        $in_tmp = !$in_tmp;
    }
    if ($in_tmp) {
        @{$a}[$lo .. $lo + $n - 1] = @{$tmp}[0 .. $n - 1];
    }
}

sub msd_radix {
    my ($a, $lo, $n, $shift, $diff_mask, $tmp) = @_;
    while ($shift >= 0 && (($diff_mask >> $shift) & 255) == 0) { $shift -= 8; }
    return if $shift < 0 || $n <= 1;
    if ($n <= $SCRATCH_CAP) { lsd_scratch_sort($a, $lo, $n, $diff_mask, $tmp); return; }

    my @count = (0) x 256;
    for (my $i = $lo; $i < $lo + $n; $i++) { $count[($a->[$i] >> $shift) & 255]++; }
    my @cursor = (0) x 256;
    my @end_pos = (0) x 256;
    my $sum = 0;
    for (my $b = 0; $b < 256; $b++) {
        my $c = $count[$b];
        if ($c == $n) { msd_radix($a, $lo, $n, $shift - 8, $diff_mask, $tmp); return; }
        $cursor[$b] = $sum;
        $sum += $c;
        $end_pos[$b] = $sum;
    }

    for (my $b = 0; $b < 256; $b++) {
        my $b_end = $end_pos[$b];
        while ($cursor[$b] < $b_end) {
            my $pos = $cursor[$b];
            my $x = $a->[$lo + $pos];
            my $target = ($x >> $shift) & 255;
            if ($target == $b) { $cursor[$b]++; next; }
            while (1) {
                my $dst = $cursor[$target]++;
                my $y = $a->[$lo + $dst];
                $a->[$lo + $dst] = $x;
                $x = $y;
                $target = ($x >> $shift) & 255;
                if ($target == $b) {
                    $a->[$lo + $pos] = $x;
                    $cursor[$b]++;
                    last;
                }
            }
        }
    }

    return if $shift == 0;
    my $next_mask = $diff_mask & ((1 << $shift) - 1);
    my $prev = 0;
    for (my $b = 0; $b < 256; $b++) {
        my $b_end = $end_pos[$b];
        my $cnt = $b_end - $prev;
        if ($cnt > 1) {
            if ($cnt <= $SCRATCH_CAP) { lsd_scratch_sort($a, $lo + $prev, $cnt, $next_mask, $tmp); }
            else { msd_radix($a, $lo + $prev, $cnt, $shift - 8, $next_mask, $tmp); }
        }
        $prev = $b_end;
    }
}

sub nexus_sort {
    my ($a) = @_;
    my $n = scalar(@$a);
    return if $n <= 1;
    if ($n <= 32) { small_sort($a, 0, $n); return; }
    my $first = $a->[0];
    my $diff = 0; my $sorted = 1; my $prev = $first;
    for (my $i = 1; $i < $n; $i++) {
        my $cur = $a->[$i];
        $diff |= ($cur ^ $first);
        $sorted = 0 if $cur < $prev;
        $prev = $cur;
    }
    return if $sorted || $diff == 0;
    my @tmp = (0) x $SCRATCH_CAP;
    if ($n <= $SCRATCH_CAP) { lsd_scratch_sort($a, 0, $n, $diff, \@tmp); return; }
    my $top_shift = 24;
    while ($top_shift > 0 && (($diff >> $top_shift) & 255) == 0) { $top_shift -= 8; }
    msd_radix($a, 0, $n, $top_shift, $diff, \@tmp);
}

my $n = 1_000_000;
my $s = 1101;
my @base;
$#base = $n - 1;
for (my $i = 0; $i < $n; $i++) {
    $s = ($s * 1664525 + 1013904223) & 0xFFFFFFFF;
    $base[$i] = $s;
}

my (@t_std, @t_nex);
for (0..2) {
    my @a = @base;
    my $t0 = time();
    @a = sort { $a <=> $b } @a;
    push @t_std, (time() - $t0) * 1000.0;

    my @b = @base;
    my $t1 = time();
    nexus_sort(\@b);
    push @t_nex, (time() - $t1) * 1000.0;
    for (my $i = 0; $i < $n; $i++) { die "mismatch" if $a[$i] != $b[$i]; }
}
@t_std = sort { $a <=> $b } @t_std;
@t_nex = sort { $a <=> $b } @t_nex;
printf("Perl: sort=%.3f ms | NexusSort Perl=%.3f ms (%.2fx)\n", $t_std[1], $t_nex[1], $t_std[1] / $t_nex[1]);
