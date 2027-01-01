#version 450
layout(set=2, binding=0) uniform sampler2D scene;
layout(set=2, binding=1) uniform sampler2D overlay;
layout(set=3, binding=0, std140) uniform Output {
    vec2 size;
    float enhanced;
    float resident;
};
layout(location=0) out vec4 outColor;

vec4 sampleFrame(vec2 uv) {
    vec4 base = texture(scene, uv);
    if (resident == 0.0) return base;
    vec4 hud = texture(overlay, uv);
    return vec4(hud.rgb + base.rgb * (1.0 - hud.a), hud.a > 0.0 ? 1.0 : 0.0);
}

void main() {
    vec2 uv = gl_FragCoord.xy / size;
    vec2 source = vec2(textureSize(scene, 0));
    vec4 sourcePixel = sampleFrame(uv);
    vec3 center = sourcePixel.rgb;
    outColor = vec4(center, 1.0);
    if (enhanced == 0.0 || sourcePixel.a > 0.5)
        return;

    // The upload marks HUD pixels in alpha. Filter only the world and
    // weapon colour, preserving interface text at the source resolution.
    vec2 dx = vec2(1.0 / source.x, 0);
    vec2 dy = vec2(0, 1.0 / source.y);
    vec4 west = sampleFrame(uv - dx);
    vec4 east = sampleFrame(uv + dx);
    vec4 north = sampleFrame(uv - dy);
    vec4 south = sampleFrame(uv + dy);
    // A nearby glyph must not contribute to world sharpening or edge detection.
    if (max(max(west.a, east.a), max(north.a, south.a)) >= 0.01)
        return;
    vec3 a = west.rgb, b = east.rgb, c = north.rgb, d = south.rgb;
    vec3 lo = min(center, min(min(a,b),min(c,d)));
    vec3 hi = max(center, max(max(a,b),max(c,d)));
    vec3 span = hi - lo;
    float range = max(span.r, max(span.g,span.b));
    // Diagonal edge filter. Sample along the lower-contrast axis, limit
    // the footprint and reject blends across unrelated silhouettes.
    if (range > 0.18) {
        const vec3 luma = vec3(0.299, 0.587, 0.114);
        vec2 normal = vec2(dot(a-b, luma), dot(c-d, luma));
        float gradient = length(normal);
        if (gradient > 0.14 && min(abs(normal.x), abs(normal.y)) > 0.05) {
            vec2 along = vec2(normal.y, -normal.x) / gradient / source;
            vec4 left = sampleFrame(uv - along * 0.65);
            vec4 right = sampleFrame(uv + along * 0.65);
            if (max(left.a, right.a) < 0.01) {
                vec3 filtered = clamp(0.5 * (left.rgb + right.rgb), lo, hi);
                outColor.rgb = mix(center, filtered, 0.65);
            }
            return;
        }
    }
    float gain = 0.45 * (1.0 - smoothstep(0.10, 0.24, range));
    vec3 detail = center - 0.25 * (a + b + c + d);
    outColor.rgb = clamp(center + gain * detail, lo, hi);
}
