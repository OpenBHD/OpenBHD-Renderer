#version 450
#extension GL_EXT_samplerless_texture_functions : require

layout(set = 1, binding = 0) uniform texture2D input0;
layout(set = 1, binding = 1) uniform texture2D input1;
layout(set = 1, binding = 2) uniform texture2D input2;
layout(location = 0) out vec4 result;
layout(push_constant) uniform Camera {
    layout(offset = 16) ivec2 viewport;
} camera;

vec2 resolution = vec2(textureSize(input0, 0));
vec4 metrics = vec4(1.0 / resolution, resolution);

// The combined target has unused rows below the square scope.
bool outsideLens() {
    return int(gl_FragCoord.x) >= camera.viewport.x &&
           int(gl_FragCoord.y) >= int(resolution.x) - camera.viewport.x;
}

// Clamp taps and diagonal searches to the camera which owns this pixel.
// LUT sizes are independent of the scene and use their full image domain.
ivec4 bounds(ivec2 dim) {
    ivec2 lo = ivec2(0), hi = dim - 1;
    if (all(equal(dim, ivec2(resolution)))) {
        if (int(gl_FragCoord.x) < camera.viewport.x) {
            hi.x = min(hi.x, camera.viewport.x - 1);
        } else {
            lo.x = camera.viewport.x;
            hi.y = min(hi.y, dim.x - camera.viewport.x - 1);
        }
    }
    return ivec4(lo, hi);
}

// SMAA uses fractional offsets to recover neighboring edge pairs and to
// interpolate LUT entries. Every texture is a sampled image without a sampler.
vec4 linearSample(texture2D tex, vec2 uv) {
    ivec2 dim = textureSize(tex, 0);
    ivec4 range = bounds(dim);
    vec2 p = clamp(uv * vec2(dim) - 0.5, vec2(range.xy), vec2(range.zw));
    ivec2 a = ivec2(p), b = min(a + 1, range.zw);
    vec2 f = fract(p);
    vec4 row0 = mix(texelFetch(tex, a, 0), texelFetch(tex, ivec2(b.x, a.y), 0), f.x);
    vec4 row1 = mix(texelFetch(tex, ivec2(a.x, b.y), 0), texelFetch(tex, b, 0), f.x);
    return mix(row0, row1, f.y);
}

vec4 pointSample(texture2D tex, vec2 uv) {
    ivec2 dim = textureSize(tex, 0);
    ivec4 range = bounds(dim);
    return texelFetch(tex, clamp(ivec2(uv * vec2(dim)), range.xy, range.zw), 0);
}

#define SMAA_CUSTOM_SL 1
#define SMAA_PRESET_HIGH 1
#define SMAA_RT_METRICS metrics
#define SMAATexture2D(tex) texture2D tex
#define SMAATexturePass2D(tex) tex
#define SMAASampleLevelZero(tex, uv) linearSample(tex, uv)
#define SMAASampleLevelZeroPoint(tex, uv) pointSample(tex, uv)
#define SMAASampleLevelZeroOffset(tex, uv, offset) linearSample(tex, (uv) + vec2(offset) * metrics.xy)
#define SMAASample(tex, uv) pointSample(tex, uv)
#define SMAASamplePoint(tex, uv) pointSample(tex, uv)
#define SMAASampleOffset(tex, uv, offset) pointSample(tex, (uv) + vec2(offset) * metrics.xy)
#define SMAA_FLATTEN
#define SMAA_BRANCH
#define lerp mix
#define saturate(a) clamp(a, 0.0, 1.0)
#define mad(a,b,c) ((a)*(b)+(c))
#define float2 vec2
#define float3 vec3
#define float4 vec4
#define int2 ivec2
#define int3 ivec3
#define int4 ivec4
#define bool2 bvec2
#define bool3 bvec3
#define bool4 bvec4
