#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"
bash tests/check.sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 2
exec ./build/kizami "$@"
