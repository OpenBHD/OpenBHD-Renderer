#!/bin/sh
# Build the game bridge and 64-bit Vulkan worker from a clean DXVK tree.
set -eu
src=$(CDPATH='' cd -- "$(dirname "$0")" && pwd)
out=${1:?usage: sh build.sh OUTPUT}
mkdir -p "$out"
out=$(realpath "$out")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
dxvk="$work/dxvk"
rev=83247ae03db742faee609d31619a86dcdbfe0a3e
git clone --depth 1 --branch v3.2.1 https://github.com/doitsujin/dxvk.git "$dxvk"
if [ "$(git -C "$dxvk" rev-parse HEAD)" != "$rev" ]; then
    echo 'Unexpected upstream DXVK revision' >&2
    exit 1
fi
# Use the recorded gitlinks at each level, including dxbc-spirv's own headers.
git -C "$dxvk" submodule update --init --recursive --depth 1 --jobs 4
python3 -B "$src/tools/materials.py" "$dxvk"
python3 -B "$src/shaders/smaa/prepare.py" "$dxvk"
python3 -B "$src/tools/patch.py" "$dxvk"
python3 -B "$src/tools/wide.py" "$dxvk"
export SOURCE_DATE_EPOCH=$(git -C "$dxvk" log -1 --format=%ct)
cd "$dxvk"
meson setup --cross-file build-win32.txt --buildtype release --wrap-mode=nodownload \
    -Denable_dxgi=false -Denable_d3d10=false -Denable_d3d11=false -Dstrip=true "$work/build"
ninja -C "$work/build" -j "${BHD_JOBS:-4}"
meson setup --cross-file build-win64.txt --buildtype release --wrap-mode=nodownload \
    -Denable_dxgi=false -Denable_d3d8=false -Denable_d3d10=false -Denable_d3d11=false \
    -Dstrip=true "$work/build64"
ninja -C "$work/build64" -j "${BHD_JOBS:-4}"
sh "$src/tools/stage.sh" "$dxvk" "$work/build" "$out"
python3 -B "$src/tools/check.py" "$out"
check_export() {
    "$1-w64-mingw32-objdump" -p "$out/$2.dll" | grep -Eq "[[:space:]]$3$" || {
        echo "Missing $3 export in $2.dll" >&2
        exit 1
    }
}
check_export i686 d3d8 Direct3DCreate8
check_export i686 d3d9 Direct3DCreate9
check_export x86_64 BHDRender64 BhdWorker
