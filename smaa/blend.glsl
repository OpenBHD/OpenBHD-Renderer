void main() {
    vec2 uv = gl_FragCoord.xy * metrics.xy;
    vec4 offset;
    SMAANeighborhoodBlendingVS(uv, offset);
    result = SMAANeighborhoodBlendingPS(uv, offset, input0, input1);
}
