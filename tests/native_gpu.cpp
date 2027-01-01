// Read back the actual presentation window through X11 on an isolated display.
#include "presenter.hpp"
#include <SDL3/SDL.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <cassert>
#include <iostream>
#include <vector>

int main() {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::cerr << SDL_GetError() << '\n';
        return 1;
    }
    SDL_Window *window = SDL_CreateWindow("Presentation test", 640, 360,
                                          SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE);
    assert(window);
    auto props = SDL_GetWindowProperties(window);
    auto display = static_cast<Display *>(SDL_GetPointerProperty(
        props, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr));
    Window xid = SDL_GetNumberProperty(props, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0);
    assert(display && xid);
    try {
        obhd::Presenter gpu(window);
        for (int width : {640, 803, 320}) {
            int height = width * 9 / 16;
            assert(SDL_SetWindowSize(window, width, height));
            SDL_SyncWindow(window);
            std::vector<uint32_t> pixels(size_t(width) * height, 0x204080);
            for (int y = 0; y < height / 2; ++y)
                for (int x = 0; x < width / 2; ++x)
                    pixels[y * width + x] = 0xFF7010;
            pixels[width * 2 + 3] = 0x00FF00;
            pixels[width * 2 + 4] = 0xFFFFFF;
            pixels[width * 2 + 5] = 0x000000;
            for (int y = 19; y <= 21; ++y)
                for (int x = 19; x <= 21; ++x)
                    pixels[y * width + x] = x == 19 ? 0x909090 : 0x808080;
            pixels[20 * width + 20] = 0x888888;
            for (int y = 29; y < 32; ++y)
                for (int x = 29; x < 32; ++x)
                    pixels[y * width + x] = x == 29 ? 0x909090 : 0x808080;
            pixels[30 * width + 30] = 0xff888888;
            for (int y = 39; y < 42; ++y)
                for (int x = 39; x < 42; ++x)
                    pixels[y * width + x] = x + y > 80 ? 0xffffff : 0;
            // Same detail patch as (20,20), but the bright edge belongs to HUD text.
            for (int y = 49; y <= 51; ++y)
                for (int x = 49; x <= 51; ++x)
                    pixels[y * width + x] = x == 49 ? 0xff909090 : 0x808080;
            pixels[50 * width + 50] = 0x888888;
            for (bool enhanced : {false, true}) {
                for (int i = 0; i < 6; ++i) {
                    SDL_PumpEvents();
                    gpu.draw(pixels.data(), width, height, enhanced);
                }
                SDL_Delay(100);
                XImage *image = XGetImage(display, xid, 0, 0, width, height, AllPlanes, ZPixmap);
                assert(image);
                auto at = [&](int x, int y) { return XGetPixel(image, x, y) & 0xffffff; };
                std::cout << width << ' ' << enhanced << " top " << std::hex << at(0,0)
                          << " bottom " << at(0,height-1) << " detail " << at(20,20)
                          << std::dec << std::endl;
                if (!enhanced)
                    for (int y = 0; y < height; ++y)
                        for (int x = 0; x < width; ++x)
                            assert(at(x,y) == (pixels[y * width + x] & 0xffffff));
                assert(at(3,2) == 0x00FF00 && at(4,2) == 0xFFFFFF && at(5,2) == 0);
                assert(at(20,20) == (enhanced ? 0x8A8A8A : 0x888888));
                assert(at(50,50) == 0x888888);
                assert(at(30,30) == 0x888888);
                assert(enhanced ? at(40,40) > 0 && at(40,40) < 0x808080 : at(40,40) == 0);
                XDestroyImage(image);
            }
        }
        try {
            gpu.draw(nullptr, 0, -1, false);
            assert(false);
        } catch (const std::invalid_argument &) {}
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    SDL_DestroyWindow(window);
    SDL_Quit();
}
