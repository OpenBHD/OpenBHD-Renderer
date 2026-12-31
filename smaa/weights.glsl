void main() {
    vec2 uv = gl_FragCoord.xy * metrics.xy;
    vec2 pixel;
    vec4 offsets[3];
    SMAABlendingWeightCalculationVS(uv, pixel, offsets);
    result = SMAABlendingWeightCalculationPS(uv, pixel, offsets, input0, input1, input2, vec4(0));
}
