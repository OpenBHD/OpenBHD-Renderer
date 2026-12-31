#include "../bhd_wide.h"
#include <cassert>
#include <cmath>

struct Buffer { unsigned BackBufferWidth, BackBufferHeight; };
struct View { unsigned X, Y, Width, Height; };
struct Vertex { float x, y, padding[8]; };
static_assert(sizeof(Vertex) == 40);

int main() {
    dxvk::BhdWide display;
    Buffer game{1024, 768};
    setenv("BHD_WIDTH", "3440", 1);
    setenv("BHD_HEIGHT", "1440", 1);
    display.configure(game);
    assert(display.expanded());
    assert(display.main(View{0, 0, 3440, 1440}));
    assert(display.perspective(View{3440, 0, 1440, 1440}));
    assert(!display.perspective(View{3440, 0, 1440, 1000}));
    assert(std::abs(display.horizontal - 1920.f/3440.f) < .0001f);

    Vertex batch[] = {{12, 500, {}}, {170, 560, {}}};
    auto widget = [&] { return display.widget(reinterpret_cast<const uint8_t*>(batch), 2); };
    assert(widget() == display.left);
    batch[0].x = 810;
    assert(widget() == display.center);
    batch[1].x = 950;
    assert(widget() == display.right);
    batch[1].y = 100;
    assert(widget() == display.center);
    assert(display.hudX(display.center) == 0);
    float halfExtra = .5f*(3440.f*768/1440-1024);
    float margin = .025f*3440*768/1440;
    assert(std::abs(halfExtra + display.hudX(display.left) + 12 - margin) < .001f);
    assert(std::abs(halfExtra - display.hudX(display.right) + 18 - margin) < .001f);

    for (const char *bad : {"9999", "3440px", "0", "-1", "900", ""}) {
        setenv("BHD_WIDTH", bad, 1);
        game = {1024, 768};
        display.configure(game);
        assert(!display.width && !display.expanded());
        assert(game.BackBufferWidth == 1024 && game.BackBufferHeight == 768);
    }
}
