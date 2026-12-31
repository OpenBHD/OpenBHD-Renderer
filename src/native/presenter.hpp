#pragma once

#include <cstdint>
#include <memory>

struct SDL_Window;
struct SDL_GPUDevice;
struct SDL_GPUTexture;

namespace obhd {
// Owns the Vulkan device and swapchain, never the SDL window. Create, draw
// and destroy on the window thread, before calling SDL_DestroyWindow.
class Presenter {
    struct State;
    std::unique_ptr<State> state;

public:
    explicit Presenter(SDL_Window *window);
    ~Presenter();
    SDL_GPUDevice *device() const; // Borrowed until the presenter is destroyed.
    Presenter(const Presenter &) = delete;
    Presenter &operator=(const Presenter &) = delete;

    // Tightly packed 0x00RRGGBB rows (0xffRRGGBB for protected HUD pixels), starting at the top left.
    // With a resident scene, pixels contains a premultiplied BGRA HUD layer.
    void draw(const uint32_t *pixels, int width, int height, bool enhanced,
              SDL_GPUTexture *scene = nullptr);
};
} // namespace obhd
