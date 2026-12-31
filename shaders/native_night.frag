#version 450
layout(set=2, binding=0) uniform sampler2D scene;
layout(set=2, binding=1) uniform sampler2D world;
layout(set=2, binding=2) uniform sampler2D foreground;
layout(set=2, binding=3) uniform sampler2D glow;
layout(set=3, binding=0, std140) uniform Grid { int stride; };
layout(location=0) out vec4 color;

float column(ivec2 p, float fy) {
    float top = texelFetch(glow, p, 0).r;
    float bottom = texelFetch(glow, p + ivec2(0,1), 0).r;
    return (6.0 / float(stride*stride)) * (top + fy * (bottom-top));
}

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    ivec3 c = ivec3(texelFetch(scene, p, 0).rgb * 255.0 + 0.5);
    float x = float((54*c.r + 183*c.g + 19*c.b + 128) >> 8);
    float z = texelFetch(world, p, 0).r;
    bool sky = z < 0.0 || (z == 0.0 && texelFetch(foreground, p, 0).r == 0.0);
    float green = sky ? 55.0 + 1.716*x : 57.0 + 211.0*x/(16.0+x);
    float hot = clamp((x-65.0)/120.0, 0.0, 1.0);
    float spill = max(0.0, (green-55.0)*0.225);
    int g = int(green + hot*30.0 + 0.5);
    int rb = int(spill + (255.0-spill)*hot*hot*(3.0-2.0*hot) + 0.5);

    ivec2 cell = (p + stride/2) / stride;
    ivec2 offset = (p + stride/2) % stride;
    float fy = float(offset.y) / float(stride);
    float a = column(cell, fy);
    float b = column(cell + ivec2(1,0), fy);
    int light = int(a + (b-a)*float(offset.x)/float(stride) + 0.5);
    g = min(255, g + light);
    rb = min(g, rb + light/5 + max(0, light-120));
    color = vec4(rb,g,rb,0)/255.0;
}
