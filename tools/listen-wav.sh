#!/usr/bin/env bash
# 中核の音を耳で確かめる WAV を書き出す(WSL、g++)。
# 使い方: tools/listen-wav.sh [出力先]    省くと demo/core-listen(git の管理外)
set -euo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd)
out=${1:-$repo/demo/core-listen}
work=$repo/build-listen-wav
mkdir -p "$work" "$out"
cmake -S "$repo" -B "$work" -DCMAKE_BUILD_TYPE=Release -DRPF_BUILD_PLUGIN=OFF > "$work/configure.log"
cmake --build "$work" --target rpf_core --parallel > "$work/build.log"
g++ -std=c++17 -O2 -Wall -Wextra -Werror -I"$repo/core/include" "$repo/tools/listen-wav.cpp" \
  "$work/core/librpf_core.a" "$work/core/librpf_ymfm.a" -o "$work/listen-wav"
"$work/listen-wav" "$out"
