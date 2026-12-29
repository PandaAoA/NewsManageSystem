#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"
cmake_bin=cmake
if ! command -v cmake >/dev/null && [[ -x build/tools/cmake/data/bin/cmake ]]; then
    cmake_bin=build/tools/cmake/data/bin/cmake
fi
if command -v brew >/dev/null; then
    prefix=$(brew --prefix)
    export CMAKE_PREFIX_PATH="${OPENSSL_PREFIX:-$prefix/opt/openssl@3}:$prefix/opt/jpeg-turbo:$prefix:${CMAKE_PREFIX_PATH:-}"
fi
"$cmake_bin" -S . -B build -DCMAKE_BUILD_TYPE=Debug "$@"
"$cmake_bin" --build build --target news_cli --parallel 6
