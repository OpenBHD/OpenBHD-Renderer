"""Check CPU architectures before the launcher embeds a staged renderer."""
from pathlib import Path
from struct import unpack_from
import sys


def check(path, machine, dll):
    data = path.read_bytes()
    base = unpack_from('<I', data, 60)[0]
    signature, actual = unpack_from('<4sH', data, base)
    flags = unpack_from('<H', data, base + 22)[0]
    if data[:2] != b'MZ' or signature != b'PE\0\0' or actual != machine or bool(flags & 0x2000) != dll:
        raise ValueError(f"Invalid image type or CPU architecture for {path}")


def staged(root):
    for name in ('d3d8.dll', 'd3d9.dll'):
        check(root / name, 0x14c, True)
    check(root / 'BHDRender64.dll', 0x8664, True)
    check(root / 'BHDRender64.exe', 0x8664, False)
    print('Verified x86 Direct3D bridge and x64 worker')


if __name__ == '__main__':
    staged(Path(sys.argv[1]))
