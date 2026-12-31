#!/bin/sh
set -eu
out=${1:?Usage: sh tools/native_shaders.sh OUTPUT_DIRECTORY}
mkdir -p "$out"
root=$(cd "$(dirname "$0")/.." && pwd)
tmp=$(mktemp -d)
trap 'rm -f "$tmp/vertex" "$tmp/fragment" "$tmp/mesh_vertex" "$tmp/mesh_fragment"; rmdir "$tmp"' EXIT
glslangValidator -V "$root/shaders/bhd_triangle.vert" -o "$tmp/vertex"
glslangValidator -V "$root/shaders/native_present.frag" -o "$tmp/fragment"
glslangValidator -V "$root/shaders/native_mesh.vert" -o "$tmp/mesh_vertex"
glslangValidator -V "$root/shaders/native_mesh.frag" -o "$tmp/mesh_fragment"
python3 - "$tmp" "$out" <<'PY'
from pathlib import Path
import sys

source, target = map(Path, sys.argv[1:])
with (target / 'obhd_spirv.hpp').open('w', encoding='ascii') as stream:
    stream.write('namespace obhd::spirv {\n')
    for name in ('vertex', 'fragment', 'mesh_vertex', 'mesh_fragment'):
        code = (source / name).read_bytes()
        stream.write('alignas(4) constexpr unsigned char ' + name + '[] = {\n')
        for start in range(0, len(code), 24):
            stream.write(','.join(map(str, code[start:start+24])) + ',\n')
        stream.write('};\n')
    stream.write('}\n')
PY
