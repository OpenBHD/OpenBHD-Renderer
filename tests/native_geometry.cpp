#include "geometry.hpp"
#include "presenter.hpp"
#include <SDL3/SDL.h>
#include <cassert>
#include <cstdio>
using namespace obhd;
int main() {
    assert(SDL_Init(SDL_INIT_VIDEO));
    auto window = SDL_CreateWindow("Geometry test", 640, 360, SDL_WINDOW_VULKAN);
    assert(window);
    try {
        Presenter presenter(window);
        Geometry geom(presenter.device());
        std::vector<MeshVertex> tris;
        for (float z : {2.f, 4.f}) {
            for (auto p : {std::pair<float, float>{-1, -1}, {1, -1}, {0, 0}}) {
                MeshVertex v{{p.first * z, p.second * z, z},
                             {0, 0},
                             {0, 0, 0},
                             z == 2.f ? 0xff0000u : 0x00ff00u,
                             0};
                tris.push_back(v);
            }
        }
        for (int w : {640, 803, 320}) {
            int h = w * 9 / 16;
            Camera c{{float(w), float(h), float(h) / 2, float(h) / 2}, {1, 1, 1, 0}, {}, {}};
            std::vector<uint32_t> p(size_t(w) * h, 0x112233);
            std::vector<float> d(size_t(w) * h, 0.f);
            auto i = h / 4 * w + w / 2;
            d[i] = .75f;
            geom.draw(p.data(), d.data(), w, h, c, tris, {}, 0);
            fprintf(stderr, "%dx%d rgb %x %x %x z %f %f\n", w, h, p[i], p[i + 1],
                    p[3 * h / 4 * w + w / 2], d[i], d[i + 1]);
            assert(p[i] == 0x112233 && p[i + 1] == 0xff0000 && p[3 * h / 4 * w + w / 2] == 0x112233);
            assert(d[i] == .75f && d[i + 1] == .5f);
            auto textured = tris;
            for (size_t k = 0; k < 3; k++)
                textured[k].material = 0x80000001u;
            std::vector<uint32_t> data(15);
            data[1] = 1;
            data[2] = 0xffffffffu;
            data[11] = data[12] = 1;
            data[13] = 14;
            for (uint32_t pass : {1, 2, 3, 4}) {
                std::fill(d.begin(), d.end(), 0.f);
                data[14] = pass == 1 ? 0xff5577ffu : pass == 3 ? 0x00666666u : 0xffeeee00u;
                geom.draw(p.data(), d.data(), w, h, c, textured, data, 10 * w + (pass == 2 ? 1 : pass));
                const uint32_t expected = pass <= 2 ? 0x5577ffu : pass == 3 ? 0x00ff00u : 0xeeee00u;
                fprintf(stderr, "pass %u rgb %x z %f\n", pass, p[i], d[i]);
                assert(p[i] == expected && d[i] == (pass == 3 ? .25f : .5f));
            }
            presenter.draw(p.data(), w, h, true);
        }
    } catch (std::exception &e) {
        fprintf(stderr, "Exception %s\n", e.what());
        return 1;
    }
    SDL_DestroyWindow(window);
    SDL_Quit();
}
