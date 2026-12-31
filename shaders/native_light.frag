#version 450
layout(set=2, binding=0) uniform sampler2D depth;
layout(set=2, binding=1) uniform sampler2D albedo;
layout(set=3, binding=0, std140) uniform Source {
    vec4 camera; // origin, focal length, power
    vec4 center; // view position and radius
    vec4 axis;   // direction and glass width
    vec4 tint;   // RGB and glass height
};
layout(location=0) out vec4 color;

void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    float q = texelFetch(depth, pixel, 0).r;
    float power = camera.w;
    bool fire = axis.w == 0.0;
    bool flood = dot(axis.xyz, axis.xyz) > 0.5;
    vec3 added = vec3(0.0);
    if (!fire && center.z > 0.035) {
        vec2 lamp = camera.xy + camera.z * center.xy / center.z;
        float front = center.z - axis.w - 0.08;
        ivec2 size = textureSize(depth, 0);
        if (all(greaterThanEqual(lamp, vec2(0))) && all(lessThan(lamp, vec2(size))) &&
            texelFetch(depth, ivec2(lamp), 0).r * front > 1.0)
            discard;
        if (q * front <= 1.0) {
            float glow = max(2.0, camera.z * axis.w * (flood ? 3.0 : 8.0) / center.z);
            vec2 d = (vec2(pixel) - lamp) / glow;
            float f = max(0.0, 1.0 - dot(d,d));
            added += 0.11 * power * f*f*f;
        }
    }
    // Reconstruct visible surfaces only. Sky can receive the halo, never a pool.
    if (q > 0.0 && q * (center.z + center.w) >= 1.0) {
        vec3 delta = vec3((vec2(pixel) - camera.xy) / camera.z, 1.0) / q - center.xyz;
        float d2 = dot(delta,delta);
        float f = 1.0 - d2 / (center.w * center.w);
        if (f > 0.0 && (fire || delta.y >= -tint.w)) {
            vec3 base = texelFetch(albedo, pixel, 0).rgb;
            float pool = power * f*f;
            if (fire) {
                added += (1.2 * base + 12.0/255.0) * pool * f*f;
            } else if (flood) {
                float axial = dot(delta, axis.xyz);
                float cone = smoothstep(0.54, 0.94, axial * inversesqrt(max(0.001, d2)));
                bool glass = abs(axial) < 0.12 && d2 - axial*axial < 0.1024;
                added += glass ? vec3(120.0/255.0 * power)
                               : (65.0/255.0 + 0.48 * base) * pool * 1.25 * cone;
            } else {
                bool glass = dot(delta.xz,delta.xz) <= axis.w*axis.w && delta.y <= tint.w;
                added += glass ? vec3(200.0/255.0 * power) : (14.0/255.0 + 1.8 * base) * pool;
            }
        }
    }
    color = vec4(added * tint.rgb, 0.0);
}
