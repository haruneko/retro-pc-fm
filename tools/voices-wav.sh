#!/usr/bin/env bash
# 用意した音色の試し聞きの WAV を書き出し、測った表を出す(WSL、g++、python3 と numpy、scipy)。
# 使い方: tools/voices-wav.sh [出力先]    省くと demo/voices
set -euo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd)
out=${1:-$repo/demo/voices}
work=$repo/build-listen-wav
rm -rf "$work/probe"
mkdir -p "$work/probe" "$out"
cmake -S "$repo" -B "$work" -DCMAKE_BUILD_TYPE=Release -DRPF_BUILD_PLUGIN=OFF > "$work/configure.log"
cmake --build "$work" --target rpf_core --parallel > "$work/build.log"
g++ -std=c++17 -O2 -Wall -Wextra -Werror -I"$repo/core/include" "$repo/tools/voices-wav.cpp" \
  "$work/core/librpf_core.a" "$work/core/librpf_ymfm.a" -o "$work/voices-wav"
"$work/voices-wav" "$out" "$work/probe"
python3 "$repo/tools/measure-voices.py" "$work/probe"
