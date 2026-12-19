#!/bin/bash
# Build and run the host tests (any C++17 compiler; no other dependencies).
set -e
cd "$(dirname "$0")/.."
mkdir -p tests/out
for t in dld_test looper_test; do
  echo "== $t"
  ${CXX:-c++} -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter tests/$t.cpp -o tests/out/$t
  tests/out/$t
done
echo "demo renders in tests/out/*.wav"
