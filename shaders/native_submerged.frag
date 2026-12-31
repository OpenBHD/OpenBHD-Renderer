#version 450
layout(set=2, binding=0) uniform sampler2D scene;
layout(set=2, binding=1) uniform sampler2D depth;
layout(set=2, binding=2) uniform sampler2D waves;
layout(set=3, binding=0, std140) uniform View {
    float horizon, focal, amount;
    uint fog;
};
layout(location=0) out vec4 color;

// Match the byte interpolation used by sky::mix, including truncation.
uvec3 blend(uvec3 a, uvec3 b, uint weight) {
    return (a * (256u - weight) + b * weight) >> 8u;
}

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    float q = texelFetch(depth, p, 0).r;
    color = texelFetch(scene, p, 0);
    uvec3 rgb = uvec3(color.rgb * 255.0 + 0.5);
    uvec3 haze = (uvec3(fog) >> uvec3(16u, 8u, 0u)) & 255u;
    if (amount < 0.0) {
        // Foreground pass: depth is cleared before drawing the weapon.
        if (!(q > 0.0)) return;
        rgb = blend(rgb, haze, 94u);
    } else {
        float slope = (horizon - gl_FragCoord.y) / focal;
        float side = (p.x - 0.5 * textureSize(scene, 0).x) / focal;
        float exitDepth = slope > 0.0 ? amount / slope : 1250.0;
        float distance = q > 0.0 ? 1.0 / q : 1250.0;
        float lateral = 1.0 + side * side;
        if (exitDepth < distance && slope * slope < 1.28 * lateral) {
            float wave = texelFetch(waves, p, 0).r;
            rgb = blend(haze, rgb, uint(12.0 + 10.0 * clamp(wave, -1.0, 1.0)));
        }
        float travel = min(distance, exitDepth) * sqrt(lateral + slope * slope);
        rgb = blend(haze, rgb, uint(224.0 * exp(-0.21 * travel)));
    }
    color = vec4(vec3(rgb) / 255.0, 0.0);
}
