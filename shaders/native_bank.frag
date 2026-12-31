#version 450
layout(set=2, binding=0) uniform sampler2D source;
layout(set=2, binding=1) uniform sampler2D visibility;
layout(set=3, binding=0, std140) uniform Lens {
    vec2 origin;
    vec2 rotation;
};
layout(location=0) out vec4 color;
layout(location=1) out float reciprocalDepth;

// Two fixed-point interpolation stages match the software view's truncation.
uvec3 rgb(ivec2 p) {
    return uvec3(texelFetch(source, p, 0).rgb * 255.0 + 0.5);
}
uvec3 blend(uvec3 a, uvec3 b, uint f) {
    return (a * (256u - f) + b * f) >> 8;
}
void main() {
    vec2 offset = gl_FragCoord.xy - origin;
    ivec2 last = textureSize(source, 0) - 1;
    vec2 at = 0.5 * vec2(last) + vec2(dot(offset, rotation),
                                       dot(offset, vec2(-rotation.y, rotation.x)));
    at = clamp(at, vec2(0), vec2(last));
    ivec2 a = ivec2(at), b = min(a + 1, last);
    uvec2 f = uvec2(fract(at) * 256.0);
    uvec3 top = blend(rgb(a), rgb(ivec2(b.x, a.y)), f.x);
    uvec3 bottom = blend(rgb(ivec2(a.x, b.y)), rgb(b), f.x);
    color = vec4(vec3(blend(top, bottom, f.y)) / 255.0, 0.0);
    // Never interpolate depth across a foreground silhouette.
    ivec2 nearest = mix(a, b, greaterThanEqual(f, uvec2(128)));
    reciprocalDepth = texelFetch(visibility, nearest, 0).r;
}
