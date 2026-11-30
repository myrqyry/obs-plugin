#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
engine="${OBS_CI_ENGINE_ROOT:?Missing verified shared engine}"
pin="${ENGINE_REVISION:?Missing immutable engine pin}"
[[ "$(git -C "$engine" rev-parse HEAD)" == "$pin" ]]
[[ "$TARGET" == linux-x86_64 ]]
exec bash "$engine/scripts/run-linux-caller.sh" "$root"
