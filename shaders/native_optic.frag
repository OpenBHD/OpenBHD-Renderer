#version 450
layout(set=2, binding=0) uniform sampler2D lens;
layout(set=3, binding=0, std140) uniform Aperture {
    ivec2 center;
    float radius;
    float dotRadius;
};
layout(location=0) out vec4 color;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    ivec2 d = p - center;
    float r2 = dot(vec2(d), vec2(d));
    if (r2 > radius * radius) discard;
    if (dotRadius > 0.0) {
        color = r2 <= dotRadius * dotRadius ? vec4(244,34,19,0)/255.0 : texelFetch(lens,p,0);
    } else {
        ivec2 sampleAt = textureSize(lens,0)/2 + d;
        color = d.x == 0 || d.y == 0 ? vec4(25,26,24,0)/255.0 : texelFetch(lens,sampleAt,0);
    }
}
