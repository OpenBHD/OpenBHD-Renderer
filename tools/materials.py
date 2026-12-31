"""Bake seamless tangent normal, roughness and height tiles into the renderer."""
from pathlib import Path
import sys
import numpy as np


def bake():
    rng = np.random.default_rng(4091)
    y, x = np.mgrid[:512, :512]
    u, v = x / 512, y / 512

    def noise(fx, fy=None):
        fy = fy or fx
        grid = rng.uniform(-1, 1, (fy, fx))
        a, b = (u * fx).astype(int), (v * fy).astype(int)
        t, s = u * fx - a, v * fy - b
        t, s = t*t*(3-2*t), s*s*(3-2*s)
        right = (a + 1) % fx
        down = (b + 1) % fy
        return ((1-s)*((1-t)*grid[b, a]+t*grid[b, right]) +
                s*((1-t)*grid[down, a]+t*grid[down, right]))

    def tile(height, strength, roughness):
        dx, dy = (strength*(np.roll(height, 1, axis)-np.roll(height, -1, axis))
                  for axis in (1, 0))
        scale = .5 / np.sqrt(1 + dx*dx + dy*dy)
        return np.stack([.5+dx*scale, .5+dy*scale, roughness, .5+height], axis=2)

    ripples = np.sin(np.pi*2*(v*17+u*3+.65*noise(3)))
    grit = noise(512)
    sand = tile(.10*ripples+.18*noise(32)+.11*noise(98)+.12*grit,
                1.95, .84+.085*grit+.05*noise(28))
    pits = np.maximum(0., noise(105)-.38)
    stone = tile(.19*noise(9)+.14*noise(40)+.09*noise(220)-.46*pits,
                 2.4, .71+.26*pits+.14*noise(60))
    brush = noise(6, 445)
    steel = tile(.03*brush+.012*noise(512)+.055*noise(32),
                 2.1, .43+.09*brush+.08*noise(13))
    warp, weft = np.cos(u*2*np.pi*64), np.cos(v*2*np.pi*64)
    twill = np.cos((u-v)*2*np.pi*32)
    cloth = tile(.09*(warp+weft)+.068*twill*(warp-weft)+.045*noise(340),
                 2., .82+.06*twill+.04*noise(80))
    atlas = np.vstack([np.hstack([sand, stone]), np.hstack([steel, cloth])])
    return np.rint(np.clip(atlas, 0, 1)*255).astype(np.uint8)


if __name__ == '__main__':
    output = Path(sys.argv[1]) / 'src/d3d9/bhd_material.h'
    if not output.exists() or output.stat().st_mtime < Path(__file__).stat().st_mtime:
        data = bake().tobytes()
        escaped = [f'\\x{i:02x}' for i in range(256)]
        with output.open('w') as stream:
            stream.write('static const unsigned char bhdMaterial[] =\n')
            for i in range(0, len(data), 128):
                stream.write('"' + ''.join(map(escaped.__getitem__, data[i:i+128])) + '"\n')
            stream.write(';\n')
