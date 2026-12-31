#!/bin/sh
# Exercise the real Vulkan swapchain, isolated from the desktop and audio.
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d "${TMPDIR:-/var/tmp}/obhd-gpu.XXXXXXXX")
pid=
cleanup() {
    if [ -n "$pid" ]; then
        kill "$pid" 2>/dev/null || true
        wait "$pid" 2>/dev/null || true
    fi
    rm -rf "$out"
}
trap cleanup EXIT
sh tools/native_shaders.sh "$out"
flags=$(pkg-config --cflags --libs sdl3 x11)
# shellcheck disable=SC2086
"${CXX:-g++}" -std=c++17 -I"$out" -Isrc/native -Wall -Wextra -Werror \
    tests/native_gpu.cpp src/native/presenter.cpp $flags -o "$out/test"
# shellcheck disable=SC2086
"${CXX:-g++}" -std=c++17 -I"$out" -Isrc/native -Wall -Wextra -Werror \
    tests/native_geometry.cpp src/native/geometry.cpp src/native/presenter.cpp $flags -o "$out/mesh"

unset WAYLAND_DISPLAY
export SDL_VIDEODRIVER=x11 SDL_AUDIODRIVER=dummy
# TigerVNC emulates vblank. Immediate mode tests the actual shader output
# without a long wait on the virtual monitor. No TCP listener is opened.
export MESA_VK_WSI_PRESENT_MODE=immediate
Xvnc -displayfd 3 -geometry 1280x720 -depth 24 -rfbport -1 \
    -rfbunixpath "$out/vnc" -rfbunixmode 0600 -SecurityTypes None \
    -nolisten tcp 3>"$out/display" &
pid=$!
for i in $(seq 1 100); do
    if [ -s "$out/display" ]; then break; fi
    kill -0 "$pid"
    sleep .05
done
test -s "$out/display"
DISPLAY=":$(cat "$out/display")"
export DISPLAY
timeout -k 3 45 "$out/test"
timeout -k 3 45 "$out/mesh"
