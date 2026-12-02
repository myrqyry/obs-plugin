#!/usr/bin/env bash
# Explicit hardware qualification; no downloads, no live plugin install.
set -euo pipefail
if [[ $# != 4 && $# != 5 ]]; then
  echo "usage: $0 SDK_PREFIX ORT_API17_INCLUDE ORT_CUDA_LIBRARY MODEL_PATH [PROFILE_ID]" >&2
  exit 2
fi
sdk="$(realpath "$1")"
ort="$(realpath "$2")"
runtime="$(realpath "$3")"
model="$(realpath "$4")"
root="$(cd "$(dirname "$0")/.." && pwd)"
nvcc="${NVCC:-nvcc}"
arch="${CUDA_GL_ARCH:-sm_75}"
work="$(mktemp -d /tmp/obs-cuda-gl-qualification.XXXXXX)"
echo "Qualification evidence: $work"
"$nvcc" -std=c++17 -O3 --fmad=false -arch="$arch" -I "$root/src" \
  -I "$sdk/include/obs" -I "$ort" "$root/tests/cuda-gl-probe.cu" \
  -L "$sdk/lib" -lobs -ldl -o "$work/probe" 2>&1 | tee "$work/build.log"
cd "$sdk"
# Preserve the user's authenticated X display; isolate all OBS config.
env -u LIBGL_ALWAYS_SOFTWARE HOME="$work" XDG_CONFIG_HOME="$work/config" \
  XDG_DATA_HOME="$work/data" XDG_CACHE_HOME="$work/cache" \
  LD_LIBRARY_PATH="$sdk/lib:${LD_LIBRARY_PATH:-}" \
  "$work/probe" "$runtime" "$model" "${5:-0}" 2>&1 | tee "$work/test.log"
