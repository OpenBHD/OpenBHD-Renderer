#pragma once
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <cstdint>

// BHD still handles its mouse, HUD vertices and save files in the game
// resolution. Scale only the actual presentation surfaces and GPU transforms.
namespace dxvk {
struct BhdWide {
    unsigned gameW = 0, gameH = 0, width = 0, height = 0;
    float horizontal = 1.f;
    enum Anchor : uint8_t { center, left, right } hud = center;
    bool clipCanvas = false;
    bool centerHud = false;

    // Keep the UI within a centered 16:9 rectangle on very wide monitors
    // when requested. Both HUD geometry and inset viewports use this value.
    float hudWidth() const {
        float canvas = float(width) * gameH / height;
        return centerHud ? std::min(canvas, gameH * (16.f / 9.f)) : canvas;
    }
    float insetLeft() const {
        return width * .5f - .475f * hudWidth() * height / gameH;
    }

    // BHD positions the status panel 12 logical pixels from the left and
    // the radar 18 from the right. Keep both 2.5% inside the physical frame.
    bool expanded() const { return width && horizontal < 1.f; }
    float hudX(Anchor side) const {
        if (side == center) return 0;
        float canvas = hudWidth();
        float halfExtra = .5f * (canvas - gameW);
        float margin = .025f * canvas;
        return side == left ? -halfExtra + margin - 12.f : halfExtra - margin + 18.f;
    }
    float hudY(Anchor side) const {
        return side == center ? 0 : 6.f - .025f * gameH;
    }

    // Classify a complete batch, including text, by its logical bounds.
    // A single glyph or triangle must never be moved separately from it.
    Anchor widget(const uint8_t *vertices, unsigned count) const {
        bool onLeft = true, onRight = true;
        for (unsigned i = 0; i < count; i++) {
            float xy[2];
            std::memcpy(xy, vertices + i * 40, sizeof(xy));
            if (xy[1] < .54f * gameH) return center;
            onLeft &= xy[0] < .30f * gameW;
            onRight &= xy[0] > .63f * gameW;
            if (!onLeft && !onRight) return center;
        }
        return onLeft ? left : right;
    }

    static unsigned dimension(const char *key) {
        const char *s = std::getenv(key);
        if (!s || !*s) return 0;
        char *end = nullptr;
        auto x = std::strtol(s, &end, 10);
        return !*end && x > 0 && x <= 5120 ? unsigned(x) : 0;
    }

    template<class Params>
    void configure(Params &p) {
        *this = {};
        unsigned w = dimension("BHD_WIDTH"), h = dimension("BHD_HEIGHT");
        if (w < 1024 || h < 720 || h > 2160 || w < h || w > 4*h ||
            !p.BackBufferWidth || !p.BackBufferHeight)
            return;
        const char *hudMode = std::getenv("BHD_HUD");
        centerHud = hudMode && !std::strcmp(hudMode, "16:9");
        gameW = p.BackBufferWidth;
        gameH = p.BackBufferHeight;
        width = p.BackBufferWidth = w;
        height = p.BackBufferHeight = h;
        horizontal = (float(gameW) * height) / (float(gameH) * width);
    }

    template<class Viewport>
    bool main(const Viewport &vp) const {
        return width && vp.X == 0 && vp.Y == 0 && vp.Width == width && vp.Height == height;
    }

    // The Weapons Overhaul lens shares a target with the main camera.
    // Its projection is already multiplied by the wide viewport aspect.
    template<class Viewport>
    bool perspective(const Viewport &vp) const {
        return main(vp) || (width && vp.X == width && !vp.Y && vp.Width == vp.Height);
    }
};
}
