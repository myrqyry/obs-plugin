#!/usr/bin/env bash
# Native Linux/physical OpenGL; explicit trusted local SDK, ORT and model.
set -euo pipefail
if [[ $# != 4 ]]; then
  echo "usage: $0 SDK_PREFIX ORT_API17_INCLUDE ORT_CUDA_LIBRARY MODEL_PATH" >&2
  exit 2
fi
sdk="$(realpath "$1")"
ort="$(realpath "$2")"
runtime="$(realpath "$3")"
model="$(realpath "$4")"
root="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d /tmp/obs-reduced-benchmark.XXXXXX)"
echo "Benchmark evidence: $work"
"${CXX:-c++}" -std=c++17 -O3 -ffp-contract=off -I "$root/src" -I "$sdk/include/obs" -isystem "$ort" \
  "$root/tests/benchmark-reduced-staging.cpp" -L "$sdk/lib" -lobs -ldl -pthread -o "$work/probe" 2>&1 | tee "$work/build.log"
cd "$sdk"
env -u LIBGL_ALWAYS_SOFTWARE HOME="$work" XDG_CONFIG_HOME="$work/config" \
  XDG_CACHE_HOME="$work/cache" XDG_DATA_HOME="$work/data" \
  LD_LIBRARY_PATH="$sdk/lib:${LD_LIBRARY_PATH:-}" "$work/probe" "$runtime" "$model" "$root/data/effects/starter-edge-unpack.effect" 2>&1 | tee "$work/test.log"
