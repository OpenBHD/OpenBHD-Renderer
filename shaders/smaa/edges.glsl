void main() {
    if (outsideLens()) {
        result = vec4(0.0);
        return;
    }
    vec2 uv = gl_FragCoord.xy * metrics.xy;
    vec4 offsets[3];
    SMAAEdgeDetectionVS(uv, offsets);
    result = vec4(SMAAColorEdgeDetectionPS(uv, offsets, input0), 0.0, 0.0);
}
