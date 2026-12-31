#version 450
layout(set=2, binding=0) uniform sampler2D image;
layout(set=3, binding=0, std140) uniform Grid { int stride; };
layout(location=0) out float glow;

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    ivec2 size = textureSize(image, 0);
    glow = 0.0;
    if (stride > 0) {
        // Sum each block once, leaving a zero border for screen edges.
        ivec2 start = (p - 1) * stride;
        if (any(lessThan(start, ivec2(0)))) return;
        ivec2 end = min(start + stride, size);
        int sum = 0;
        for (int y = start.y; y < end.y; ++y)
            for (int x = start.x; x < end.x; ++x) {
                ivec3 c = ivec3(texelFetch(image, ivec2(x,y), 0).rgb * 255.0 + 0.5);
                int value = (54*c.r + 183*c.g + 19*c.b + 128) >> 8;
                sum += max(0, value - 90);
            }
        glow = float(sum);
    } else {
        if (any(lessThan(p, ivec2(1))) || any(greaterThanEqual(p, size-1))) return;
        // One horizontal and one vertical 1:2:1 filter per iteration.
        for (int i = -1; i <= 1; ++i) {
            ivec2 q = p + ivec2(0,i);
            float row = texelFetch(image, q - ivec2(1,0), 0).r +
                  2.0 * texelFetch(image, q, 0).r + texelFetch(image, q + ivec2(1,0), 0).r;
            glow += row * (i == 0 ? 0.125 : 0.0625);
        }
    }
}
