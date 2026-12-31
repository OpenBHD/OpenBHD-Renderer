#!/bin/sh
# Package the game bridge, worker and runtime DLLs and their upstream notices as one unit.
set -eu
src=${1:?usage: sh tools/stage.sh DXVK_SOURCE BUILD OUTPUT}
build=${2:?missing build directory}
out=${3:?missing output directory}
mkdir -p "$out"
for dll in d3d8 d3d9; do
    i686-w64-mingw32-strip -o "$out/$dll.dll" "$build/src/$dll/$dll.dll"
done
x86_64-w64-mingw32-strip -o "$out/BHDRender64.dll" "${build}64/src/d3d9/d3d9.dll"
x86_64-w64-mingw32-g++ -O2 -static -s "$(dirname "$0")/../src/worker/worker.cpp" -o "$out/BHDRender64.exe"
{
    printf '%s\n' 'OpenBHD Vulkan Renderer' \
        'Modified build of DXVK 3.2.1 for Delta Force Black Hawk Down.' \
        'Upstream https://github.com/doitsujin/dxvk/tree/v3.2.1'
    for file in LICENSE subprojects/dxbc-spirv/LICENSE subprojects/libdisplay-info/LICENSE \
        include/openvr/LICENSE include/vulkan/LICENSE.md include/vulkan/LICENSES/MIT.txt \
        include/vulkan/LICENSES/Apache-2.0.txt include/spirv/LICENSE \
        subprojects/dxbc-spirv/submodules/spirv_headers/LICENSE; do
        printf '\n%s\n\n' "$file"
        cat "$src/$file"
    done
    cat "$src/SMAA-LICENSE.txt"
    cat "$(dirname "$0")/../LICENSE"
} >"$out/DXVK-LICENSE.txt"
