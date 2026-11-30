#!/usr/bin/env bash
# Explicit opt-in desktop qualification against a matching installed Debian-family
# OBS host. No live profile, display, user plugins, capture hardware or network.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
sdk="$(realpath "${1:?Pass matching Linux OBS SDK prefix}")"
host=/usr/bin/obs
bundled=/usr/lib/x86_64-linux-gnu/obs-plugins
legacy=/usr/local/lib/obs-plugins
for tool in bwrap xvfb-run timeout cmake ninja python3 readelf; do command -v "$tool" >/dev/null; done
test -x "$host"
test -d "$legacy"
test -d "$bundled"
test -f "$sdk/lib/cmake/libobs/libobsConfig.cmake"
test -f "$sdk/lib/cmake/obs-frontend-api/obs-frontend-apiConfig.cmake"
sdk_version="$(LD_LIBRARY_PATH="$sdk/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" python3 -c 'import ctypes; lib=ctypes.CDLL("libobs.so.30"); lib.obs_get_version_string.restype=ctypes.c_char_p; print(lib.obs_get_version_string().decode())')"
host_version="$(env -i PATH=/usr/bin:/bin "$host" --version)"
[[ "$host_version" == "OBS Studio - $sdk_version" ]] || { echo "SDK/desktop mismatch: $sdk_version vs $host_version"; exit 2; }
work="$(mktemp -d /tmp/obs-starter-dock-host.XXXXXX)"
echo "Isolated host evidence: $work (retained)"
module=starter-dock-probe
python3 "$root/scripts/init-plugin.py" "$work/src" --name "$module" --display-name "Starter dock probe" \
    --author Developer --email dev@example.com --website https://example.com \
    --bundle-id org.example.starterdockprobe --feature native-dock --feature audio-gain
cmake -S "$work/src" -B "$work/build" -G Ninja -DENABLE_TESTS=ON \
    -DSTARTER_ENABLE_HOST_PROBE=ON -DCMAKE_BUILD_TYPE=Release \
    -Dlibobs_DIR="$sdk/lib/cmake/libobs" -DSTARTER_TEST_SDK_PREFIX="$sdk" \
    -DCMAKE_INSTALL_LIBDIR=lib -DCMAKE_INSTALL_DATAROOTDIR=share
cmake --build "$work/build" --parallel 2
cmake --install "$work/build" --prefix "$work/installed"
mkdir -p "$work/modules" "$work/resources/template-dock-host-probe" "$work/bundled" "$work/empty" \
    "$work/home/config/obs-studio" "$work/home/runtime"
chmod 700 "$work/home/runtime"
cp "$work/installed/lib/obs-plugins/$module.so" "$work/modules/"
cp "$work/build/template-dock-host-probe.so" "$work/modules/"
cp -a "$work/installed/share/obs/obs-plugins/$module" "$work/resources/"
# Allow only bundled components needed for a functioning OBS desktop.
for m in obs-ffmpeg obs-x264 obs-outputs rtmp-services obs-transitions image-source obs-filters; do
    cp "$bundled/$m.so" "$work/bundled/"
done
printf '[General]\nFirstRun=true\n' > "$work/home/config/obs-studio/user.ini"
for phase in fresh restore-open restore-closed; do
    receipt="$work/$phase.receipt"
    env -i PATH=/usr/bin:/bin LANG=C.UTF-8 HOME="$work/home" \
        XDG_CONFIG_HOME="$work/home/config" XDG_DATA_HOME="$work/home/data" \
        XDG_CACHE_HOME="$work/home/cache" XDG_RUNTIME_DIR="$work/home/runtime" \
        OBS_PLUGINS_PATH="$work/modules" OBS_PLUGINS_DATA_PATH="$work/resources" \
        QT_QPA_PLATFORM=xcb LIBGL_ALWAYS_SOFTWARE=1 MESA_SHADER_CACHE_DISABLE=true LP_NUM_THREADS=4 \
        DBUS_SESSION_BUS_ADDRESS="unix:path=$work/home/runtime/nonexistent" \
        DBUS_SYSTEM_BUS_ADDRESS="unix:path=$work/home/runtime/nonexistent" \
        PULSE_SERVER="unix:$work/home/runtime/nonexistent-pulse" \
        STARTER_DOCK_PHASE="$phase" STARTER_DOCK_RECEIPT="$receipt" \
        xvfb-run -a -s '-screen 0 1280x720x24' timeout --kill-after=5 25 \
        bwrap --unshare-net --die-with-parent --ro-bind / / --bind "$work" "$work" \
        --tmpfs /home --tmpfs /run/user --dev /dev --proc /proc \
        --ro-bind "$work/bundled" "$bundled" --ro-bind "$work/empty" "$legacy" \
        --chdir "$work" "$host" --multi --disable-missing-files-check \
        > "$work/$phase.log" 2>&1 || { tail -60 "$work/$phase.log"; exit 1; }
    test -s "$receipt"
    cat "$receipt"
    grep -q '^PASS ' "$receipt"
    grep -F "[$module] plugin unloaded" "$work/$phase.log"
done
echo "Actual OBS desktop dock lifecycle: PASS ($sdk_version)"
