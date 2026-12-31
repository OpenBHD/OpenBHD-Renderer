// First-person geometry uses a separate depth range. BHD switches to
// pre-transformed vertices for the HUD without changing the projection.
void D3D9DeviceEx::BhdDraw(bool leavingScope) {
    if (!m_bhd || m_bhd->done || !m_state.renderTargets[0])
        return;
    auto &scene = *m_bhd;
    // Once the view has been captured, further world draws (including
    // particle batches) cannot trigger the post pass. Leave them untouched.
    // Keep counting every qualifying draw when profiling.
    if (!leavingScope && !scene.needsGeometrySample() &&
        (!m_state.vertexDecl || !m_state.vertexDecl->TestFlag(D3D9VertexDeclFlag::HasPositionT)))
        return;
    const auto &vp = m_state.viewport;
    if (vp.X || vp.Y || vp.Width < 500 || vp.MaxZ < 0.9f)
        return;
    auto *target = m_state.renderTargets[0]->GetCommonTexture();
    const auto *desc = target->Desc();
    // Weapons Overhaul uses one wide render target with a second square
    // viewport immediately to the right. Finish it before CopyRects.
    bool scoped = !desc->IsBackBuffer && vp.Height == desc->Height &&
                  desc->Width == vp.Width + bhdLensSize(vp.Height);
    if ((!scoped && !desc->IsBackBuffer) || (leavingScope && !scoped))
        return;
    if (!leavingScope) {
        if (!m_state.vertexDecl ||
            !m_state.vertexDecl->TestFlag(D3D9VertexDeclFlag::HasPositionT)) {
            auto &p = m_state.transforms[GetTransformIndex(D3DTS_PROJECTION)];
            if (p[2][3] == 1.0f && p[3][2] < 0 && p[0][0] > 0 && p[1][1] > 0 &&
                m_state.renderStates[D3DRS_ZENABLE]) {
                if (++scene.draws == 24) {
                    scene.camera = {2.f / (vp.Width * p[0][0]),
                                    2.f / (vp.Height * p[1][1]),
                                    p[2][2] * (vp.MaxZ - vp.MinZ) + vp.MinZ,
                                    -p[3][2] * (vp.MaxZ - vp.MinZ),
                                    int(vp.Width),
                                    int(vp.Height),
                                    scene.frames,
                                    0,
                                    {},
                                    {}};
                    auto &v = m_state.transforms[GetTransformIndex(D3DTS_VIEW)];
                    // D3D view space is Y up. Our sampled image is Y down.
                    scene.camera.inverseView = tryInverse(v).value_or(Matrix4(1.f));
                    for (auto &entry : m_state.lights) {
                        if (!entry.isEnabled || entry.light.Type != D3DLIGHT_DIRECTIONAL)
                            continue;
                        auto dir = entry.light.Direction;
                        if (dir.y >= -.05f || dir.y < -.99f)
                            continue;
                        auto incoming = v * Vector4(-dir.x, -dir.y, -dir.z, 0.f);
                        auto rgb = entry.light.Diffuse;
                        scene.camera.sun = {incoming.x, -incoming.y, incoming.z,
                                            std::clamp((rgb.r + rgb.g + rgb.b) / 2.1f, 0.f, 1.f)};
                        break;
                    }
                }
            }
            return;
        }
        if (scoped)
            return;
    }
    if (scene.draws < 24 || !m_state.depthStencil)
        return;
    auto color = target->GetImage();
    auto depth = m_state.depthStencil->GetCommonTexture()->GetImage();
    if (!color || !depth || color->info().extent != depth->info().extent ||
        color->info().extent.height != vp.Height)
        return;
    scene.done = true;
    if (scene.bypass)
        return;
    EmitCs([pass = &scene, color, depth, camera = scene.camera](DxvkContext *ctx) {
        pass->render(ctx, color, depth, camera);
    });
}
