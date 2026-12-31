#version 450
layout(set=2, binding=0) uniform sampler2D lens;
layout(set=3, binding=0, std140) uniform Aperture {
    ivec2 center;
    float radius;
};
layout(location=0) out float visibility;

void main() {
    ivec2 delta = ivec2(gl_FragCoord.xy) - center;
    if (dot(vec2(delta), vec2(delta)) > radius * radius) discard;
    ivec2 size = textureSize(lens, 0);
    ivec2 p = size/2 + delta;
    if (any(lessThan(p, ivec2(0))) || any(greaterThanEqual(p, size))) discard;
    // Negative marks sky through the lens, independent of the weapon behind it.
    visibility = texelFetch(lens, p, 0).r == 0.0 ? -1.0 : 1.0;
}
