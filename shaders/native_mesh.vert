#version 450

layout(location=0) in vec3 position;
layout(location=1) in vec2 uv;
layout(location=2) in vec3 normal;
layout(location=3) in uint color;
layout(location=4) in uint material;

layout(set=1, binding=0, std140) uniform Camera {
    vec4 lens; // width, height, focal distance, horizon
    vec4 gain;
    vec4 haze;
    vec4 sun;
};

layout(location=0) out vec3 eyePosition;
layout(location=1) out vec2 texCoord;
layout(location=2) out vec3 eyeNormal;
layout(location=3) flat out uint tint;
layout(location=4) flat out uint surface;
layout(location=5) noperspective out vec2 affineUV;

void main() {
    // Software raster samples are at integer coordinates. SDL's positive
    // clip Y points up, while the camera and pixel coordinates point down.
    vec2 center = vec2(lens.x * 0.5, lens.w) + vec2(0.5);
    vec2 screen = center * position.z + lens.z * position.xy;
    vec2 clip = (screen * 2.0 / lens.xy - position.z) * vec2(1.0, -1.0);
    gl_Position = vec4(clip, 0.035, position.z);
    eyePosition = position;
    texCoord = affineUV = uv;
    eyeNormal = normal;
    tint = color;
    surface = material;
}
