#version 450
layout(location=0) in vec4 center;  // projected XY, reciprocal depth, diameter
layout(location=1) in vec4 basis;   // cos/size, sin/size, opacity, contact fade
layout(location=2) in uvec4 image;  // offset, width, height, RGB + additive flag
layout(set=1, binding=0, std140) uniform Viewport { vec4 scale; };
layout(location=0) flat out vec4 sprite;
layout(location=1) flat out vec4 transform;
layout(location=2) flat out uvec4 material;

void main() {
    // Conservative rotation bounds with half a pixel of guard area on each side.
    // The fragment stage checks the exact half-open UV interval.
    vec2 corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0;
    vec2 pixel = center.xy + 0.5 + corner * (0.71 * center.w + 0.5);
    gl_Position = vec4(pixel * scale.xy + vec2(-1.0, 1.0), 0.0, 1.0);
    sprite = center;
    transform = basis;
    material = image;
}
