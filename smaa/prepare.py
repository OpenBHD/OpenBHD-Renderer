"""Generate BHD's three SMAA 1x passes from the pinned reference implementation."""
from hashlib import sha256
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parent
REV = "71c806a838bdd7d517df19192a20f0c61b3ca29d"
FILES = {
    "SMAA.hlsl": "4db53d92ef0b45661f8450303589ffabce93c352cae4282a6f32dd2b80efbeb9",
    "Textures/AreaTex.h": "1933bf43ce86ba71f7ed5f0fa94b148610c634dc3395b9bc67a817d51ee73af2",
    "Textures/SearchTex.h": "1fac315ab5f87b60083c9b8387af17f056204d3d1bf21500f2acc5b3e8c1a37a",
}


def read(target, key):
    dest = target / Path(key).name
    if not dest.exists():
        url = f"https://raw.githubusercontent.com/iryoku/smaa/{REV}/{key}"
        data = subprocess.check_output(["curl", "-fsSL", "--retry", "3", url])
    else:
        data = dest.read_bytes()
    if sha256(data).hexdigest() != FILES[key]:
        raise SystemExit(f"Invalid SMAA source: {key}")
    dest.write_bytes(data)
    return data.decode("latin-1").replace("\r\n", "\n")


def prepare(dxvk):
    target = dxvk / "src/d3d9"
    cache = dxvk / "bhd-smaa"
    cache.mkdir(exist_ok=True)
    # No discard. The renderer uses DONT_CARE load ops for transient targets.
    source = read(cache, "SMAA.hlsl")
    if source.count("discard;") != 3:
        raise SystemExit("Unexpected SMAA edge detector")
    source = source.replace("discard;", "return vec2(0.0);")
    header = "#pragma once\n" + read(cache, "Textures/AreaTex.h") + "\n" + read(cache, "Textures/SearchTex.h")
    (target / "bhd_smaa.h").write_text(header)
    (dxvk / "SMAA-LICENSE.txt").write_bytes((ROOT / "LICENSE.txt").read_bytes())
    prefix = (ROOT / "common.glsl").read_text()
    for stage in ("edges", "weights", "blend"):
        entry = (ROOT / f"{stage}.glsl").read_text()
        (target / "shaders" / f"bhd_{stage}.frag").write_text(prefix + "\n" + source + "\n" + entry)


if __name__ == "__main__":
    prepare(Path(sys.argv[1]))
