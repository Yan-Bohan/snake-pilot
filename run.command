#!/bin/bash
set -e
cd "$(dirname "$0")"
source_file="graph_algorithms/snake.cpp"
if [[ ! -x snake || "$source_file" -nt snake ]]; then
  clang++ -O3 -std=c++17 "$source_file" -o snake
fi
exec ./snake "$@"
