"""Integrate the BHD pass into a disposable checkout of the pinned DXVK tree."""
import filecmp
import shutil
import sys
from pathlib import Path

source = Path(__file__).resolve().parents[1]
target = Path(sys.argv[1]) / 'src/d3d9'


def insert(filename, anchor, extra):
    path = target / filename
    text = path.read_text()
    if extra.strip() in text:
        return
    if text.count(anchor) != 1:
        raise SystemExit(f"Unsupported DXVK revision at {filename}: {anchor}")
    path.write_text(text.replace(anchor, anchor + extra))


# Exported opaque Vulkan handles belong to the Vulkan driver. They are
# neither D3DKMT resources nor D3D shared NT textures.
insert("../dxvk/dxvk_memory.cpp",
       "  void DxvkResourceAllocation::initKmtHandles(VkExternalMemoryHandleTypeFlagBits handleType) {",
       "\n    if (handleType == VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT) return;")
insert("d3d9_device.h", "    Rc<DxvkDevice>                  m_dxvkDevice;",
       "\n    std::unique_ptr<class BhdRenderer> m_bhd;\n    void BhdDraw(bool leavingScope=false);")
insert("d3d9_device.cpp", '#include "d3d9_initializer.h"', '\n#include "bhd_scope.h"\n#include "bhd_scene.h"\n#include "bhd_bridge.h"')
insert("d3d9_device.cpp", "    m_converter        = new D3D9FormatHelper(m_dxvkDevice);",
       "\n    m_bhd = std::make_unique<BhdRenderer>(m_dxvkDevice.ptr());")
insert("d3d9_device.cpp", "  void D3D9DeviceEx::PrepareDraw(D3DPRIMITIVETYPE PrimitiveType, bool UploadVBOs, bool UploadIBO) {",
       "\n    BhdDraw();")
insert("d3d9_device.cpp", 'namespace dxvk {',
       '\n#include "bhd_draw.inc"')
insert("d3d9_device.cpp", "    // D3DCLEAR_ZBUFFER and D3DCLEAR_STENCIL are invalid flags",
       """
    if (m_bhd && (Flags & (D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER)) == (D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER)
        && m_state.viewport.Width >= 500 && m_state.renderTargets[0]) {
      auto desc = m_state.renderTargets[0]->GetCommonTexture()->Desc();
      const auto& vp = m_state.viewport;
      // Ignore the extra full-width clear issued when the scope is attached.
      if (desc->IsBackBuffer || (desc->Height == vp.Height &&
          desc->Width == vp.Width + bhdLensSize(vp.Height)))
        m_bhd->begin();
    }
""")
insert("d3d9_common_texture.cpp", "    if (isDS) {\n      imageInfo.usage  |= VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;",
       "\n      if (imageInfo.sampleCount == VK_SAMPLE_COUNT_1_BIT) imageInfo.usage |= VK_IMAGE_USAGE_SAMPLED_BIT;")
insert("d3d9_device.cpp", "    if (RenderTargetIndex == 0) {\n      // Setting Render target 0 changes viewport & scissor",
       "\n      if (texInfo && texInfo->Desc()->IsBackBuffer) BhdDraw(true);")

def sync(name):
    src = source / ("shaders" if name.endswith((".vert", ".frag")) else "src/bridge") / name
    dest = target / ('shaders' if src.suffix in ('.vert', '.frag') else '') / name
    if not dest.exists() or not filecmp.cmp(src, dest, shallow=False):
        shutil.copyfile(src, dest)


for shader in ("bhd_triangle.vert", "bhd_light.frag", "bhd_resolve.frag"):
    sync(shader)
    insert('meson.build', 'd3d9_shaders = files([', f"\n  'shaders/{shader}',")
for name in ('bhd_draw.inc', 'bhd_scene.h', 'bhd_timer.h', 'bhd_bridge.h', 'bhd_scope.h'):
    sync(name)

sync("bhd_tone.frag")
for shader in ("bhd_tone.frag", "bhd_edges.frag", "bhd_weights.frag", "bhd_blend.frag"):
    insert("meson.build", "d3d9_shaders = files([", f"\n  'shaders/{shader}',")
