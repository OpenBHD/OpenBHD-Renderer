#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -f "$out/scene" "$out/obhd_spirv.hpp"; rmdir "$out"' EXIT
sh tools/native_shaders.sh "$out"
# shellcheck disable=SC2046
"${CXX:-g++}" -std=c++17 -I"$out" -Isrc/native -Wall -Wextra -Werror \
    tests/native_scene.cpp src/native/geometry.cpp $(pkg-config --cflags --libs sdl3) -o "$out/scene"
export SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy
timeout -k 3 60 "$out/scene"
