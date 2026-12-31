#version 450
layout(set=2, binding=0) uniform usampler2D field;
layout(set=2, binding=1) uniform sampler2D detail;
layout(set=3, binding=0, std140) uniform GroundLight {
    vec4 illumination; // gain and fog density
    vec4 land;         // near ground gain and classic repeat
    vec4 haze;         // fog color and focal length
    vec4 camera;       // map origin and heading
};
layout(location=0) out vec4 color;

float reliefAt(vec2 uv, int level) {
    int size = textureSize(detail, level).x;
    vec2 at = uv * float(size) - 0.5;
    ivec2 a = ivec2(floor(at)) & (size-1);
    ivec2 b = (a+1) & (size-1);
    vec2 f = fract(at);
    float tl = texelFetch(detail, a, level).r;
    float tr = texelFetch(detail, ivec2(b.x,a.y), level).r;
    float bl = texelFetch(detail, ivec2(a.x,b.y), level).r;
    float br = texelFetch(detail, b, level).r;
    float top = tl + f.x * (tr-tl);
    return top + f.y * ((bl + f.x * (br-bl)) - top);
}

float contrast(vec2 uv, float footprint) {
    float texels = footprint * float(textureSize(detail,0).x);
    int level = 0, last = textureQueryLevels(detail)-1;
    while (texels > 2.0 && level < last) {
        texels *= 0.5;
        ++level;
    }
    float a = reliefAt(uv, level);
    if (texels <= 1.0 || level == last) return a;
    return a + (texels-1.0) * (reliefAt(uv, level+1)-a);
}

vec3 quantize(vec3 c) {
    return floor(clamp(c + 0.5, 0.0, 255.0));
}

vec3 shade(vec3 base, vec3 gain, float fog) {
    vec3 lit = base * gain;
    return quantize(lit + (haze.rgb-lit)*fog);
}

void main() {
    uvec4 pixel = texelFetch(field, ivec2(gl_FragCoord.xy), 0);
    uint flags = pixel.x >> 24;
    if ((flags & 16u) == 0u) discard;
    bool wet = (flags & 1u) != 0u;
    bool relief = (flags & 2u) != 0u;
    bool enhanced = (flags & 4u) != 0u;
    bool classic = (flags & 8u) != 0u;
    vec3 base = vec3((pixel.x >> 16) & 255u, (pixel.x >> 8) & 255u, pixel.x & 255u);
    float distance = uintBitsToFloat(pixel.y);
    if (relief) {
        float side = (gl_FragCoord.x - float(textureSize(field,0).x)*0.5) / haze.w;
        vec2 ray = camera.zw + side * vec2(camera.w,-camera.z);
        float period = enhanced ? 24.0 : land.w;
        vec2 uv = (camera.xy + ray*distance) * vec2(1.0,-1.0) / period;
        float grain = contrast(uv, uintBitsToFloat(pixel.z) / period);
        float amount = enhanced ? clamp(grain*1.18, -0.4, 0.4) : grain;
        float fade = enhanced ? (90.0-distance)/60.0 : (45.0-distance)/15.0;
        base = quantize(base * (1.0 + amount * clamp(fade,0.0,1.0)));
    }
    vec2 shadow = unpackUnorm2x16(pixel.w);
    base = quantize(mix(base, vec3(29,38,49), shadow.x));
    float fog = min(1.0, distance * illumination.w);
    vec3 lit;
    if (relief || (!wet && classic && distance < 150.0)) {
        lit = shade(base, land.rgb, fog);
        if (!relief && distance > 75.0)
            lit = quantize(mix(lit, shade(base, illumination.rgb, fog), (distance-75.0)/75.0));
    } else {
        lit = shade(base, illumination.rgb, fog);
    }
    color = vec4(quantize(mix(lit, vec3(6,10,18), shadow.y)) / 255.0, 0.0);
}
