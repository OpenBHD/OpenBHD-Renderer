"""Exercise the SMAA edge pass with synthetic colors on a headless EGL context."""
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

os.environ.setdefault("LIBGL_ALWAYS_SOFTWARE", "1")
import moderngl
import numpy as np

ROOT = Path(__file__).resolve().parents[1]


def generate():
    with TemporaryDirectory() as temp:
        output = Path(temp) / "src/d3d9/shaders"
        output.mkdir(parents=True)
        subprocess.run([sys.executable, "-B", ROOT / "shaders/smaa/prepare.py", temp], check=True)
        return (output / "bhd_edges.frag").read_text()


def test_edges():
    ctx = moderngl.create_standalone_context(backend="egl", require=450)
    print(ctx.info["GL_RENDERER"])
    # Adapt descriptor declarations and built-in names for desktop GLSL.
    fragment = generate().replace("#extension GL_EXT_samplerless_texture_functions : require", "")
    fragment = fragment.replace("#include", "include")  # Upstream comments contain example directives.
    fragment = fragment.replace("layout(set = 1, binding = ", "layout(binding = ")
    fragment = fragment.replace("texture2D ", "sampler2D ")
    fragment = fragment.replace("layout(push_constant)", "layout(std140, binding = 0)")
    vertex = (ROOT / "shaders/bhd_triangle.vert").read_text().replace("gl_VertexIndex", "gl_VertexID")
    program = ctx.program(vertex_shader=vertex, fragment_shader=fragment)
    ctx.buffer(np.array([0, 0, 0, 0, 32, 24, 0, 0], dtype="i4")).bind_to_uniform_block(0)
    # 32 x 24 scene, 16 x 16 scope, unused space under the lens.
    image = np.zeros((24, 48, 4), dtype="u1")
    image[:, :16, 0] = 255
    image[:, 16:32, 1] = 76  # Nearly equal Rec. 709 luminance to pure red
    image[:16, 32:, :3] = 255
    image[16:, 32::2, :3] = 255
    texture = ctx.texture((48, 24), 4, image.tobytes())
    texture.use(0)
    output = ctx.simple_framebuffer((48, 24), components=4)
    output.use()
    ctx.vertex_array(program, []).render(vertices=3)
    pixels = np.frombuffer(output.read(components=4), dtype="u1").reshape(24, 48, 4)
    assert np.all(pixels[:, 16, 0] == 255), "Missing equal-luminance edge"
    assert not pixels[:, 32:].any(), "Edge at scope border or unused rows"
    assert not pixels[:, :16].any() and not pixels[:, 17:32].any(), "False edge in a flat area"
    print("Checked equal-luminance edges, scope separation and unused lens rows")


if __name__ == "__main__":
    test_edges()
