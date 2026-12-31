#version 450
layout(location=0) flat in vec4 sprite;
layout(location=1) flat in vec4 transform;
layout(location=2) flat in uvec4 material;
layout(set=2, binding=0) uniform sampler2D depth;
layout(set=2, binding=1, std430) readonly buffer Images { uint texels[]; };
layout(location=0) out vec4 color;

vec4 sampleAt(uvec2 p) {
    return unpackUnorm4x8(texels[material.x + p.y * material.y + p.x]).bgra;
}

void main() {
    float q = texelFetch(depth, ivec2(gl_FragCoord.xy), 0).r;
    if (q > sprite.z) discard;
    vec2 offset = floor(gl_FragCoord.xy) - sprite.xy;
    vec2 uv = vec2(dot(transform.xy, offset), dot(vec2(-transform.y, transform.x), offset)) + 0.5;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThanEqual(uv, vec2(1.0)))) discard;

    uvec2 hi = material.yz - 1u;
    vec2 at = clamp(uv * material.yz - 0.5, vec2(0.0), vec2(hi));
    uvec2 a = uvec2(at), b = min(a + 1u, hi);
    vec2 f = fract(at);
    vec4 value = mix(mix(sampleAt(a), sampleAt(uvec2(b.x, a.y)), f.x),
                     mix(sampleAt(uvec2(a.x, b.y)), sampleAt(b), f.x), f.y);
    bool add = (material.w & 0x80000000u) != 0u;
    float alpha = transform.z * (add ? 1.0 : value.a);
    if (transform.w > 0.0 && q > 0.0)
        alpha *= clamp((1.0 / q - 1.0 / sprite.z) / transform.w, 0.0, 1.0);
    if (alpha <= 0.0) discard;
    // Premultiplied alpha with zero source alpha keeps the destination
    // intact for additive flashes without changing pipeline or draw order.
    vec3 tint = unpackUnorm4x8(material.w).bgr;
    color = vec4(value.rgb * tint * alpha, add ? 0.0 : alpha);
}
