#!/bin/bash
set -e
cd "$(dirname "$0")"
if [[ ! -x snake || snake.cpp -nt snake ]]; then
  clang++ -O3 -std=c++17 snake.cpp -o snake
fi
exec ./snake "$@"
