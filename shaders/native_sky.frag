#version 450
layout(set=2, binding=0) uniform usampler2D rows;
layout(set=2, binding=1) uniform usampler2D clouds;
layout(set=3, binding=0, std140) uniform Sky { uint texels; };
layout(location=0) out vec4 color;

uvec3 rgb(uint c) {
    return (uvec3(c) >> uvec3(16u, 8u, 0u)) & 255u;
}

uvec3 blend(uvec3 a, uvec3 b, uint f) {
    return (a * (256u - f) + b * f) >> 8u;
}

uvec3 sampleAt(uint i) {
    if (i >= texels) return uvec3(0u);
    return rgb(texelFetch(clouds, ivec2(i & 255u, i >> 8u), 0).r);
}

uvec3 layer(uint base, uint width, uvec4 stepUV, uint x) {
    // The engine advances unsigned 16.16 coordinates with wraparound.
    uvec2 uv = stepUV.xy + x * stepUV.zw;
    uvec2 f = (uv >> 8u) & 255u;
    uvec2 a = (uv >> 16u) & (width - 1u);
    uvec2 b = (a + 1u) & (width - 1u);
    uint top = base - 1u + a.y * width, bottom = base - 1u + b.y * width;
    return blend(blend(sampleAt(top + a.x), sampleAt(top + b.x), f.x),
                 blend(sampleAt(bottom + a.x), sampleAt(bottom + b.x), f.x), f.y);
}

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    uvec4 sky = texelFetch(rows, ivec2(0, p.y), 0);
    uvec3 result = rgb(sky.x);
    if (sky.y != 0u) {
        uvec4 params = texelFetch(rows, ivec2(1, p.y), 0);
        uvec3 upper = result, lower = uvec3(128u);
        if (params.z != 0u)
            upper = layer(params.z, params.y, texelFetch(rows, ivec2(2, p.y), 0), uint(p.x));
        if (params.w != 0u)
            lower = layer(params.w, params.y, texelFetch(rows, ivec2(3, p.y), 0), uint(p.x));
        uvec3 cloud = min((upper * lower * rgb(params.x)) >> 14u, uvec3(255u));
        result = blend(result, cloud, sky.y);
    }
    if (sky.z != 0u) result = blend(result, rgb(sky.w), sky.z);
    color = vec4(vec3(result) / 255.0, 0.0);
}
