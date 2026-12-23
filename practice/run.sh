#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"
case "${1:-}" in
  [1-8]|all|ui) ;;
  *) echo "用法：./run.sh 1～8 [alt] | all | ui"; exit 1 ;;
esac
if (( $# > 2 )) || [[ $# == 2 && ( $2 != alt || $1 == all || $1 == ui ) ]]; then
    echo "alt 仅用于单个实验，例如 ./run.sh 4 alt"; exit 1
fi
mkdir -p build
flags=(-std=c11 -g -Wall -Wextra -Wpedantic -I../include)
if command -v brew >/dev/null; then
    prefix=$(brew --prefix)
    ssl=${OPENSSL_PREFIX:-$(brew --prefix openssl@3)}
    jpeg=$(brew --prefix jpeg-turbo)
    flags+=("-I$ssl/include" "-L$ssl/lib" "-I$jpeg/include" "-L$jpeg/lib" "-I$prefix/include" "-L$prefix/lib")
fi
sources=()
for file in ../src/*.c; do
    if [[ $file != ../src/main.c || $1 == ui ]]; then sources+=("$file"); fi
done
if [[ $1 != ui ]]; then sources+=(labs/*.c); fi
clang "${flags[@]}" "${sources[@]}" -lcrypto -lpng -lturbojpeg -lncurses -o build/"$1"
program="$PWD/build/$1"
trial() {
    local dir
    dir=$(mktemp -d "$PWD/build/trial.XXXXXX")
    cp -R ../data/. "$dir/"
    cp ../docs/terminal-image.png "$dir/photo.png"
    echo "数据副本：${dir##*/build/}"
    (cd "$dir" && "$program" "$@")
}
if [[ $1 == all ]]; then
    for i in {1..8}; do trial "$i"; trial "$i" alt; done
elif [[ $1 == ui ]]; then
    trial
else
    trial "$@"
fi
