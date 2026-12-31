#version 450
layout(set=2, binding=0) uniform sampler2D scene;
layout(set=2, binding=1) uniform sampler2D depth;
layout(set=2, binding=2) uniform sampler2D mirror;
layout(set=2, binding=3) uniform usampler2D field;
layout(location=0) out vec4 color;

// Keep the two integer interpolation steps used by sky::mix. Hardware
// bilinear filtering rounds once and changes the low end of dark water.
uvec3 blend(uvec3 a, uvec3 b, uint f) {
    return (a * (256u - f) + b * f) >> 8u;
}

uvec3 unpackRGB(uint rgb) {
    return (uvec3(rgb) >> uvec3(16u, 8u, 0u)) & 255u;
}

uvec3 sampleMirror(ivec2 p) {
    return uvec3(texelFetch(mirror, p, 0).rgb * 255.0 + 0.5);
}

uvec3 reflection(vec2 uv) {
    ivec2 hi = textureSize(mirror, 0) - 1;
    vec2 at = clamp(uv, vec2(0.0), vec2(hi));
    ivec2 a = ivec2(at), b = min(a + 1, hi);
    uvec2 f = uvec2(fract(at) * 256.0);
    return blend(blend(sampleMirror(a), sampleMirror(ivec2(b.x, a.y)), f.x),
                 blend(sampleMirror(ivec2(a.x, b.y)), sampleMirror(b), f.x), f.y);
}

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    color = texelFetch(scene, p, 0);
    ivec2 index = ivec2(p.x * 2, p.y);
    vec4 water = uintBitsToFloat(texelFetch(field, index, 0));
    if (!(water.x > 0.0) || water.x != texelFetch(depth, p, 0).r ||
        any(isnan(water)) || any(isinf(water))) return;

    uvec4 overlay = texelFetch(field, index + ivec2(1, 0), 0);
    float fresnel = uintBitsToFloat(overlay.x), ripple = water.w;
    if (!(fresnel >= 0.0 && fresnel <= 1.0)) return;
    uvec3 bed = uvec3(color.rgb * 255.0 + 0.5);
    // Bit 16 extends the 8-bit bed weight to include fully exposed sand.
    uint weight = (overlay.w & 65536u) != 0u ? 256u : overlay.y >> 24u;
    bed = blend(bed, unpackRGB(overlay.y), weight);
    vec3 v = vec3(bed) * 0.46 * (1.0 - fresnel)
           + vec3(reflection(water.yz)) * fresnel * (0.85 + 0.18 * ripple);
    uvec3 rgb = uvec3(clamp(v * (1.0 + 0.19 * ripple) + 0.5, 0.0, 255.0));
    rgb = blend(rgb, unpackRGB(overlay.z), overlay.z >> 24u);
    rgb = blend(rgb, unpackRGB(0xd7ebffu), min(256u, overlay.w & 65535u));
    color = vec4(vec3(rgb) / 255.0, 0.0);
}
