#version 450
layout(set=2, binding=0) uniform sampler2D scene;
layout(set=2, binding=1) uniform sampler2D depth;
layout(set=2, binding=2) uniform sampler2D taps;
layout(set=3, binding=0, std140) uniform Camera {
    float focal;
    float horizon;
    int stride;
};
layout(location=0) out vec4 color;

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    color = texelFetch(scene, p, 0);
    float q = texelFetch(depth, p, 0).r;
    if (!(q > 1.0 / 72.0 && q < 16.0)) return;

    ivec2 lo = p / stride;
    ivec2 hi = min(lo + 1, textureSize(taps, 0) - 1);
    vec2 a = texelFetch(taps, lo, 0).rg;
    vec2 b = texelFetch(taps, ivec2(hi.x, lo.y), 0).rg;
    vec2 c = texelFetch(taps, ivec2(lo.x, hi.y), 0).rg;
    vec2 d = texelFetch(taps, hi, 0).rg;
    if (a.y + b.y + c.y + d.y < .001) return;

    // Reject interpolation through a silhouette before scaling the RGB
    // channels. Retain alpha exactly, including nonzero overlay flags.
    vec2 uv = vec2(p - lo * stride) / float(stride);
    float inv = 1.0 / (q * (.08 * q + stride * (1.0 / focal) * 2.0));
    vec4 weights = vec4(1.0 - uv.x, uv.x, 1.0 - uv.x, uv.x) *
                   vec4(1.0 - uv.y, 1.0 - uv.y, uv.y, uv.y);
    weights *= max(vec4(0.0), 1.0 - abs(q - vec4(a.x, b.x, c.x, d.x)) * inv);
    precise float amount = (weights.x * a.y + weights.y * b.y + weights.z * c.y + weights.w * d.y) /
                           max(.25, weights.x + weights.y + weights.z + weights.w);
    uint factor = 256u - uint(256.0 * amount + .5);
    uvec3 bytes = uvec3(color.rgb * 255.0 + .5);
    color.rgb = vec3((bytes * factor + 128u) >> 8u) / 255.0;
}
