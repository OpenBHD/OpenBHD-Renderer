void main() {
    vec2 uv = gl_FragCoord.xy * metrics.xy;
    vec4 offsets[3];
    SMAAEdgeDetectionVS(uv, offsets);
    result = vec4(SMAALumaEdgeDetectionPS(uv, offsets, input0), 0.0, 0.0);
}
