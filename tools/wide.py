"""Apply the BHD resolution changes after patch.py to a pinned DXVK checkout."""
from pathlib import Path
import shutil
import sys

target = Path(sys.argv[1]) / "src"
source = Path(__file__).resolve().parents[1] / "src/bridge/bhd_wide.h"
dest = target / "d3d9/bhd_wide.h"
if not dest.exists() or source.read_bytes() != dest.read_bytes():
    shutil.copyfile(source, dest)


def replace(file, old, new):
    path = target / file
    text = path.read_text()
    if new in text:
        return
    if text.count(old) != 1:
        raise SystemExit(f"Unexpected DXVK source at {file}: {old}")
    path.write_text(text.replace(old, new))


header = "d3d9/d3d9_device.h"
device = "d3d9/d3d9_device.cpp"
replace(header, "#pragma once", '#pragma once\n#include "bhd_wide.h"')
replace(header, "    void BhdDraw(bool leavingScope=false);",
        "    void BhdDraw(bool leavingScope=false);\n    BhdWide m_bhdWide;")
replace("d3d9/bhd_draw.inc", "2.f / (vp.Width * p[0][0])",
        "2.f / (vp.Width * p[0][0] * m_bhdWide.horizontal)")
replace(device, "    D3D9Format backBufferFmt = EnumerateFormat(pPresentationParameters->BackBufferFormat);",
        """    m_bhdWide.configure(*pPresentationParameters);
    D3D9Format backBufferFmt = EnumerateFormat(pPresentationParameters->BackBufferFormat);""")

# Resize before D3D8 viewport validation. A scope target is wider than the
# physical screen, so use the backbuffer dimensions, not the current target.
replace("d3d8/d3d8_device.cpp", "    // D3D8 will fail when setting a viewport", """
    D3DVIEWPORT8 physical;
    if (SUCCEEDED(res) && !pViewport->X && !pViewport->Y &&
        pViewport->Width == m_presentParams.BackBufferWidth &&
        pViewport->Height == m_presentParams.BackBufferHeight &&
        !m_backBuffers.empty() && m_backBuffers[0]) {
      D3DSURFACE_DESC back;
      if (SUCCEEDED(m_backBuffers[0]->GetDesc(&back)) &&
          back.Height == rtDesc.Height && back.Width <= rtDesc.Width) {
        physical = *pViewport;
        physical.Width = back.Width;
        physical.Height = back.Height;
        pViewport = &physical;
      }
    }

    // D3D8 will fail when setting a viewport""")

replace(device, "    // Set up and perform the actual data copy", """
    // BHD stores the transposed world-view-projection matrix in c0..c3.
    // Adjust only uploaded data, leaving the game's own copy unchanged.
    Vector4 savedX;
    bool bhdScale = ShaderType == D3D9ShaderType::VertexShader &&
        m_bhdWide.perspective(m_state.viewport);
    if (bhdScale) {
      auto &x = m_state.vsConsts->fConsts[0];
      savedX = x;
      x = x * m_bhdWide.horizontal;
    }

    // Set up and perform the actual data copy""")
replace(device, "    constants.dirty = false;\n  }\n\n\n  void D3D9DeviceEx::UpdateClipPlanes",
        """    if (bhdScale)
      m_state.vsConsts->fConsts[0] = savedX;
    constants.dirty = false;
  }


  void D3D9DeviceEx::UpdateClipPlanes""")
replace(device, "      auto Projection   = m_state.transforms[GetTransformIndex(D3DTS_PROJECTION)];",
        """      auto Projection   = m_state.transforms[GetTransformIndex(D3DTS_PROJECTION)];
      if (m_bhdWide.perspective(m_state.viewport) && Projection[2][3] == 1.f)
        Projection[0][0] *= m_bhdWide.horizontal;""")
replace(device, "      m_viewportInfo.inverseOffset = m_viewportInfo.inverseOffset * m_viewportInfo.inverseExtent;",
        """      if (m_bhdWide.main(vp)) {
        float scale = std::min(float(vp.Width) / m_bhdWide.gameW, float(vp.Height) / m_bhdWide.gameH);
        m_viewportInfo.inverseExtent[0] *= scale;
        m_viewportInfo.inverseExtent[1] *= scale;
        m_viewportInfo.inverseOffset[0] = (float(vp.Width) / scale - m_bhdWide.gameW) * .5f;
        m_viewportInfo.inverseOffset[1] = (float(vp.Height) / scale - m_bhdWide.gameH) * .5f;
        m_viewportInfo.inverseOffset[0] += m_bhdWide.hudX(m_bhdWide.hud);
        m_viewportInfo.inverseOffset[1] += m_bhdWide.hudY(m_bhdWide.hud);
      }
      m_viewportInfo.inverseOffset = m_viewportInfo.inverseOffset * m_viewportInfo.inverseExtent;""")

# The radar uses a second, square viewport in logical screen coordinates.
# Scale its rectangle at Vulkan submission, retaining the game's HUD coordinates.
replace(device, "    // Scissor rectangles. Vulkan does not provide an easy way",
        """    bool bhdInset = m_bhdWide.width && vp.X && vp.Y && vp.X + vp.Width <= m_bhdWide.gameW &&
        vp.Y + vp.Height <= m_bhdWide.gameH && m_state.renderTargets[0] &&
        m_state.renderTargets[0]->GetCommonTexture()->Desc()->IsBackBuffer;
    if (bhdInset) {
      float s = std::min(float(m_bhdWide.width) / m_bhdWide.gameW, float(m_bhdWide.height) / m_bhdWide.gameH);
      state.viewport.x = cf + vp.X*s + .5f*(m_bhdWide.width - s*m_bhdWide.gameW);
      state.viewport.y = cf + (vp.Y+vp.Height)*s + .5f*(m_bhdWide.height - s*m_bhdWide.gameH);
      if (m_bhdWide.expanded() && m_bhd && m_bhd->done && vp.Width == vp.Height &&
          vp.X > .63f*m_bhdWide.gameW && vp.Y > .54f*m_bhdWide.gameH) {
        state.viewport.x += s * m_bhdWide.hudX(BhdWide::right);
        state.viewport.y += s * m_bhdWide.hudY(BhdWide::right);
      }
      // The M-key tactical inset is an independent square viewport.
      if (m_bhdWide.expanded() && m_bhd && m_bhd->done && vp.Width == vp.Height &&
          vp.X < .10f*m_bhdWide.gameW && vp.Y < .10f*m_bhdWide.gameH) {
        state.viewport.x = cf + m_bhdWide.insetLeft();
        state.viewport.y = cf + .025f * m_bhdWide.height + vp.Height*s;
      }
      state.viewport.width *= s;
      state.viewport.height *= s;
    }
    // Scissor rectangles. Vulkan does not provide an easy way""")
replace(device, """    EmitCs([
      cViewport = state""", """    if (bhdInset) {
      state.scissor.offset = {int32_t(state.viewport.x), int32_t(state.viewport.y + state.viewport.height)};
      state.scissor.extent = {uint32_t(state.viewport.width), uint32_t(-state.viewport.height)};
    } else if (m_bhdWide.clipCanvas) {
      int32_t edge = int32_t(.5f * vp.Width * (1.f - m_bhdWide.horizontal) + .5f);
      int32_t right = std::min(int32_t(vp.Width) - edge,
                               state.scissor.offset.x + int32_t(state.scissor.extent.width));
      state.scissor.offset.x = std::max(edge, state.scissor.offset.x);
      state.scissor.extent.width = std::max(0, right - state.scissor.offset.x);
    }
    EmitCs([
      cViewport = state""")

# The game outlines the logical viewport with four black line primitives.
# Don't let them cut through the expanded scene. Match both endpoints to
# exact corners so the radar and ordinary black map lines are untouched.
anchor = "    UploadPerDrawData(StartVertex, vertexCount, firstIndex, 0,"
replace(device, anchor, """
    auto anchor = BhdWide::center;
    bool border = PrimitiveType == D3DPT_LINELIST && PrimitiveCount == 1;
    bool hud = m_bhdWide.expanded() && m_bhd && m_bhd->done;
    if ((hud || border) && m_bhdWide.main(m_state.viewport) && m_state.vertexDecl &&
        m_state.vertexDecl->TestFlag(D3D9VertexDeclFlag::HasPositionT)) {
      auto &vb = m_state.vertexBuffers[0];
      auto *buf = vb.vertexBuffer ? GetCommonBuffer(vb.vertexBuffer) : nullptr;
      uint64_t offset = vb.offset + uint64_t(StartVertex) * vb.stride;
      if (buf && vb.stride == 40 && offset + uint64_t(vertexCount)*40 <= buf->Desc()->Size) {
        auto mem = buf->GetMappedSlice();
        auto *data = mem ? static_cast<const uint8_t*>(mem->mapPtr()) : nullptr;
        if (data && hud)
          anchor = m_bhdWide.widget(data + offset, vertexCount);
        if (data && border) {
          struct Vertex { float x,y,z,w; uint32_t color; } a, b;
          std::memcpy(&a, data + offset, sizeof(a));
          std::memcpy(&b, data + offset + vb.stride, sizeof(b));
          auto corner = [&](Vertex v) {
            return !v.color && (v.x == 0 || v.x == m_bhdWide.gameW - 1) &&
                               (v.y == 0 || v.y == m_bhdWide.gameH - 1);
          };
          if (corner(a) && corner(b) && (a.x == b.x || a.y == b.y))
            return D3D_OK;
        }
      }
    }
    if (anchor != m_bhdWide.hud) {
      m_bhdWide.hud = anchor;
      m_dirty.set(D3D9DeviceDirtyFlag::FFViewport);
    }

""" + anchor)

# Loading screens clear the whole surface orange behind the artwork.
# Their progress bar uses individual Clear rectangles in game coordinates.
anchor = "    // D3DCLEAR_ZBUFFER and D3DCLEAR_STENCIL are invalid flags"
replace(device, anchor, """
    D3DRECT scaledRect;
    if (m_bhdWide.main(m_state.viewport) && (Flags & D3DCLEAR_TARGET)) {
      if (!Count && Color == 0xffff5a00)
        Color = 0xff000000;
      if (Count == 1 && pRects && pRects->x1 >= 0 && pRects->y1 >= 0 &&
          pRects->x2 <= LONG(m_bhdWide.gameW) && pRects->y2 <= LONG(m_bhdWide.gameH)) {
        float s = std::min(float(m_bhdWide.width) / m_bhdWide.gameW, float(m_bhdWide.height) / m_bhdWide.gameH);
        float x = .5f * (m_bhdWide.width - s * m_bhdWide.gameW);
        float y = .5f * (m_bhdWide.height - s * m_bhdWide.gameH);
        scaledRect = { LONG(x + s*pRects->x1 + .5f), LONG(y + s*pRects->y1 + .5f),
                       LONG(x + s*pRects->x2 + .5f), LONG(y + s*pRects->y2 + .5f) };
        pRects = &scaledRect;
      }
    }

""" + anchor)

# Full-map grid lines are drawn thousands of pixels beyond the canvas.
# Reinstate the original clipping boundary for non-gameplay 2D screens.
anchor = "    // Need to update texture masks for FFPS early so that we properly track hazards"
replace(device, anchor, """
    bool clipCanvas = m_bhdWide.expanded() && m_bhdWide.main(m_state.viewport) &&
        m_bhd && !m_bhd->draws && m_state.vertexDecl &&
        m_state.vertexDecl->TestFlag(D3D9VertexDeclFlag::HasPositionT);
    if (clipCanvas != m_bhdWide.clipCanvas) {
      m_bhdWide.clipCanvas = clipCanvas;
      m_dirty.set(D3D9DeviceDirtyFlag::ViewportScissor);
      if (clipCanvas) {
        LONG w = LONG(m_bhdWide.width), h = LONG(m_bhdWide.height);
        LONG edge = LONG(.5f * w * (1.f - m_bhdWide.horizontal) + .5f);
        D3DRECT sides[] = {{0, 0, edge, h}, {w - edge, 0, w, h}};
        if (edge > 0)
          Clear(2, sides, D3DCLEAR_TARGET, 0xff000000, 1.f, 0);
      }
    }

""" + anchor)
