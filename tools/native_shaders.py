"""Compile the native Vulkan shaders into an embedded C++17 header."""
import argparse
from pathlib import Path
from shutil import which
import subprocess
from tempfile import TemporaryDirectory

SOURCE = Path(__file__).resolve().parents[1] / "shaders"
SHADERS = {
    "vertex": "bhd_triangle.vert",
    "fragment": "native_present.frag",
    "mesh_vertex": "native_mesh.vert",
    "mesh_fragment": "native_mesh.frag",
    "ao": "native_ao.frag",
    "ao_apply": "native_ao_apply.frag",
    "sprite_vertex": "native_sprite.vert",
    "sprite_fragment": "native_sprite.frag",
    "light": "native_light.frag",
    "bank": "native_bank.frag",
    "terrain": "native_terrain.frag",
    "night": "native_night.frag",
    "night_glow": "native_night_glow.frag",
    "night_lens": "native_night_lens.frag",
    "optic": "native_optic.frag",
    "resolve": "native_resolve.frag",
    "water": "native_water.frag",
    "submerged": "native_submerged.frag",
    "sky": "native_sky.frag",
}


def generate(output, compiler):
    output.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=output) as tmp:
        header = Path(tmp) / "obhd_spirv.hpp"
        with header.open("w", encoding="ascii", newline="\n") as stream:
            stream.write("#pragma once\nnamespace obhd::spirv {\n")
            for name, source in SHADERS.items():
                binary = Path(tmp) / (name + ".spv")
                subprocess.run([compiler, "-V", SOURCE / source, "-o", binary], check=True)
                code = binary.read_bytes()
                if len(code) % 4 or not code.startswith(b"\x03\x02\x23\x07"):
                    raise ValueError(f"Invalid SPIR-V for {source}")
                stream.write("alignas(4) constexpr unsigned char " + name + "[] = {\n")
                for start in range(0, len(code), 24):
                    stream.write(",".join(map(str, code[start:start+24])) + ",\n")
                stream.write("};\n")
            stream.write("}\n")
        header.replace(output / header.name)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--compiler", default=which("glslangValidator") or which("glslang"))
    args = parser.parse_args()
    if not args.compiler:
        parser.error("Install glslang or specify --compiler")
    generate(args.output, args.compiler)
