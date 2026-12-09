#!/bin/sh
# ADPCM の host 試験: Python の符号器・復号と、C++（src/pure/Adpcm.h）の符号器・復号が bit 単位で一致するか。
# 使い方: tools/assets/test/run.sh   （g++・python3 が要る。外部から取得しない）
set -e
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
g++ -std=c++17 -O2 -Wall -Wextra -o "$tmp/adpcm_enc" "$here/../adpcm_enc.cpp"
g++ -std=c++17 -O2 -Wall -Wextra -o "$tmp/formats_test" "$here/formats_test.cpp"
python3 -I "$here/adpcm_test.py" "$tmp"
"$tmp/formats_test"
echo "合格"
