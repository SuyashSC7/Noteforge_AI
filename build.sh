#!/bin/bash
set -e

clang++ -std=c++17 -mmacosx-version-min=27.0 \
  main.cpp -I/opt/homebrew/include \
  -L/opt/homebrew/lib -lcpr -o notforge

echo "built notforge at $(date +%H:%M:%S)"