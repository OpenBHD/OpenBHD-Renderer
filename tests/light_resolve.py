"""Check half-resolution lighting at silhouettes on a headless EGL context."""
import os
from pathlib import Path

os.environ.setdefault("LIBGL_ALWAYS_SOFTWARE", "1")
import moderngl
import numpy as np


def verify():
    ctx = moderngl.create_standalone_context(backend="egl", require=450)
    shaders = Path(__file__).resolve().parents[1] / "shaders"
    vert = (shaders / "bhd_triangle.vert").read_text().replace("gl_VertexIndex", "gl_VertexID")
    frag = (shaders / "bhd_resolve.frag").read_text()
    frag = frag.replace("#extension GL_EXT_samplerless_texture_functions : require", "")
    frag = frag.replace("layout(set=1,binding=", "layout(binding=").replace("texture2D ", "sampler2D ")
    frag = frag.replace("layout(push_constant)", "layout(std140, binding=0)")
    program = ctx.program(vertex_shader=vert, fragment_shader=frag)
    params = np.zeros(28, dtype="f4")
    params[:4] = [.01, .01, 1, .1]
    params.view("i4")[4:6] = [32, 24]
    params[8:24] = np.eye(4).ravel()
    ctx.buffer(params.tobytes()).bind_to_uniform_block(0)
    # Flat grey. A thin strip at five metres falls between shading samples.
    # The distant wall is fully occluded and must not darken the strip.
    image = np.full((24, 48, 4), .5, dtype="f4")
    depth = np.full((24, 48), 1 - .1/25, dtype="f4")
    depth[:, :8] = depth[:, 15] = 1 - .1/5
    light = np.zeros((12, 16, 4), dtype="f4")
    light[:, 4:, 0] = .56
    atlas = np.zeros((1024, 1024, 4), dtype="f4")
    for index, pixels in enumerate((image, depth, light, atlas)):
        ctx.texture(pixels.shape[1::-1], 1 if pixels.ndim == 2 else 4,
                    pixels.tobytes(), dtype="f4").use(index)
    out = ctx.simple_framebuffer((48, 24), components=4, dtype="f4")
    out.use()
    ctx.vertex_array(program, []).render(vertices=3)
    pixels = np.frombuffer(out.read(components=4, dtype="f4"), dtype="f4").reshape(24, 48, 4)
    print("Unshadowed, edge, thin strip, shadowed", pixels[8, [3, 7, 15, 24], 0])
    assert np.allclose(pixels[8, [3, 7, 15], 0], .25)
    assert pixels[8, 24, 0] < .12
    assert np.allclose(pixels[:16, 32:, :3], .25)
    assert not pixels[16:, 32:].any()


if __name__ == "__main__":
    verify()
