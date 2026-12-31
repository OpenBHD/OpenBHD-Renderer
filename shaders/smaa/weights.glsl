void main() {
    if (outsideLens()) {
        result = vec4(0.0);
        return;
    }
    // SMAA computes weights only at pixels with a north or west edge.
    // Avoid all directional searches and fractional reads in smooth regions.
    if (all(equal(texelFetch(input0, ivec2(gl_FragCoord.xy), 0).rg, vec2(0.0)))) {
        result = vec4(0.0);
        return;
    }
    vec2 uv = gl_FragCoord.xy * metrics.xy;
    vec2 pixel;
    vec4 offsets[3];
    SMAABlendingWeightCalculationVS(uv, pixel, offsets);
    result = SMAABlendingWeightCalculationPS(uv, pixel, offsets, input0, input1, input2, vec4(0));
}
