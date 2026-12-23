#!/usr/bin/env bash
# 在项目根目录编译，所有输出都写入 build。
set -eu
cd "$(dirname "$0")"
mkdir -p build
if [[ -z ${OPENSSL_PREFIX:-} ]] && command -v brew >/dev/null; then
    OPENSSL_PREFIX=$(brew --prefix openssl@3)
fi
flags=(-std=c11 -Wall -Wextra -Wpedantic -g -Iinclude)
libs=(-lcrypto)
if [[ -n ${OPENSSL_PREFIX:-} ]]; then
    flags+=("-I$OPENSSL_PREFIX/include")
    libs=("-L$OPENSSL_PREFIX/lib" -lcrypto)
fi
if command -v brew >/dev/null; then
    prefix=$(brew --prefix)
    flags+=("-I$prefix/include" "-I$prefix/opt/jpeg-turbo/include")
    libs+=("-L$prefix/lib" "-L$prefix/opt/jpeg-turbo/lib")
fi
clang "${flags[@]}" src/*.c "${libs[@]}" -lpng -lturbojpeg -lncurses -o build/news_cli
