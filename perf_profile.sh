#!/bin/bash
set -eu
g++ -std=c++17 -O3 -DNDEBUG -march=native perf_runner.cpp -o perf_runner

EVENTS="cycles,instructions,L1-dcache-load-misses,LLC-load-misses,dTLB-load-misses,branch-misses"

for algo in v58 v60 std; do
  for mode in uniform hot1200; do
    echo "=== $algo / $mode ==="
    taskset -c 2 perf stat -r 3 -e "$EVENTS" ./perf_runner "$algo" "$mode" 20
  done
done

for algo in v60 std; do
  echo "=== $algo / full_u32 ==="
  taskset -c 2 perf stat -r 3 -e "$EVENTS" ./perf_runner "$algo" full_u32 20
done
