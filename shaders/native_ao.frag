#version 450
// Match the CPU's sparse contact-shadow grid. Distances are forward metres
// and q is their reciprocal, including the zero sentinel for sky.
layout(set=2, binding=0) uniform sampler2D depth;
layout(set=3, binding=0, std140) uniform Camera {
    float focal;
    float horizon;
    int stride;
};
layout(location=0) out vec2 tap;

const float nearLimit = 16.0;
const float farLimit = 1.0 / 72.0;
const vec2 spiral[4] = vec2[4](vec2(.16,.09), vec2(-.12,.36),
                               vec2(-.61,.15), vec2(-.52,-.76));

bool valid(ivec2 p, ivec2 size) {
    return all(lessThan(uvec2(p), uvec2(size)));
}

float gradient(ivec2 p, ivec2 axis, ivec2 size, float q) {
    float a = valid(p - axis, size) ? q - texelFetch(depth, p - axis, 0).r : q;
    float b = valid(p + axis, size) ? texelFetch(depth, p + axis, 0).r - q : q;
    float s = abs(a) < abs(b) ? a : b;
    return abs(s) < q * .15 ? s : 0.0;
}

void main() {
    ivec2 cell = ivec2(gl_FragCoord.xy);
    ivec2 size = textureSize(depth, 0);
    ivec2 p = cell * stride;
    float q = texelFetch(depth, p, 0).r;
    tap = vec2(q, 0.0);
    if (!(q > farLimit && q < nearLimit)) return;

    float pixel = 1.0 / focal;
    vec2 ray = (vec2(p) - vec2(size.x * .5, horizon)) * pixel;
    vec2 g = vec2(gradient(p, ivec2(1,0), size, q), gradient(p, ivec2(0,1), size, q));
    float nz = focal * (ray.x * g.x + ray.y * g.y) - q;
    float invN = 1.0 / sqrt(nz * nz + focal * focal * (g.x * g.x + g.y * g.y));
    float radius = clamp(.92 * focal * q, 4.0, 64.0);
    precise float total = 0.0;
    for (int i = 0; i < 4; ++i) {
        vec2 d = spiral[i];
        if (((cell.x ^ cell.y) & 1) != 0) d = vec2(-d.y, d.x);
        precise vec2 pos = 64.5 + d * radius;
        ivec2 offset = ivec2(pos) - 64;
        for (int side = -1; side <= 1; side += 2) {
            ivec2 delta = side * offset;
            if (!valid(p + delta, size)) continue;
            float neighbor = texelFetch(depth, p + delta, 0).r;
            float diff = neighbor - q;
            float excess = diff - g.x * delta.x - g.y * delta.y;
            if (!(neighbor > 0.0 && excess > 0.0)) continue;
            float dz = -diff / q;
            vec2 xy = delta * pixel + ray * dz;
            float d2 = xy.x * xy.x + xy.y * xy.y + dz * dz;
            float falloff = 1.0 - d2 / (neighbor * neighbor * 1.44);
            if (!(falloff > 0.0 && d2 > 0.0)) continue;
            float facing = excess * invN / sqrt(d2);
            total += max(0.0, facing - .13) * falloff * falloff;
        }
    }
    tap.y = min(.27, total * .13) * min(1.0, (q - farLimit) * 60.0);
}
