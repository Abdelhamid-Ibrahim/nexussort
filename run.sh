#!/bin/bash
set -eu
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -fsanitize=address,undefined -fno-omit-frame-pointer test60.cpp -o test60
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 ./test60
g++ -std=c++17 -O3 -DNDEBUG bench60.cpp -o bench60
./bench60 > bench60.csv
g++ -std=c++17 -O3 -DNDEBUG randomized60.cpp -o randomized60
./randomized60 > randomized60.log
cat bench60.csv
echo "---"
cat randomized60.log
