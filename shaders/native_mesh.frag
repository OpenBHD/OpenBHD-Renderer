#version 450

layout(location=0) in vec3 eyePosition;
layout(location=1) in vec2 texCoord;
layout(location=2) in vec3 eyeNormal;
layout(location=3) flat in uint tint;
layout(location=4) flat in uint surface;
layout(location=5) noperspective in vec2 affineUV;

layout(set=2, binding=0) uniform sampler2D terrainDepth;
layout(set=2, binding=1, std430) readonly buffer Materials0 { uint page0[]; };
layout(set=2, binding=2, std430) readonly buffer Materials1 { uint page1[]; };
layout(set=2, binding=3, std430) readonly buffer Materials2 { uint page2[]; };
layout(set=2, binding=4, std430) readonly buffer Materials3 { uint page3[]; };

// The page index occupies bits 25 and 26 of a 32-bit word offset.
uint word(uint offset) {
    uint index = offset & 0x1ffffffu;
    switch (offset >> 25u) {
        case 0u: return page0[index];
        case 1u: return page1[index];
        case 2u: return page2[index];
        default: return page3[index];
    }
}
layout(set=3, binding=0, std140) uniform Camera {
    vec4 lens; // width, height, focal distance, horizon
    vec4 gain; // RGB multiplier and fog density
    vec4 haze; // RGB fog in bytes and reflection clip plane relative to the eye
    vec4 sun;  // camera direction and sunlight energy
};
layout(location=0) out vec4 outColor;
layout(location=1) out float reciprocalDepth;

const uint stone = 0u, paint = 1u, steel = 2u, skin = 4u, scales = 5u, leaf = 6u;
const uint classic = 0xffffffffu;

vec3 unit(vec3 v) {
    float q = dot(v, v);
    return q > 1e-12 ? v * inversesqrt(q) : vec3(0);
}

uvec4 unpackColor(uint c) {
    return (uvec4(c) >> uvec4(16, 8, 0, 24)) & 255u;
}

// Material words 0..9 precede triples of width, height and absolute offset.
// All texture and auxiliary map offsets are in 32-bit words.
uvec3 mipInfo(uint h, uint level) {
    uint a = h + 10u + 3u * level;
    return uvec3(word(a), word(a+1), word(a+2));
}

uint address(ivec2 p, uvec2 size) {
    uvec2 xy = uvec2(p) & (size - 1u);
    return xy.y * size.x + xy.x;
}

uvec4 nearest(uint h, vec2 uv) {
    uvec3 m = mipInfo(h, 0u);
    uvec2 p = uvec2(uv * m.xy) % m.xy;
    return unpackColor(word(m.z + p.y * m.x + p.x));
}

uvec4 blend8(uvec4 a, uvec4 b, uint weight) {
    return (a * (256u - weight) + b * weight + 128u) >> 8u;
}

uvec4 bilinear(uvec3 m, vec2 uv) {
    vec2 p = uv * m.xy + 0.5;
    ivec2 i = ivec2(p);
    uvec2 f = uvec2(fract(p) * 256.0);
    uvec4 a = unpackColor(word(m.z + address(i - ivec2(1,1), m.xy)));
    uvec4 b = unpackColor(word(m.z + address(i - ivec2(0,1), m.xy)));
    uvec4 c = unpackColor(word(m.z + address(i - ivec2(1,0), m.xy)));
    uvec4 d = unpackColor(word(m.z + address(i, m.xy)));
    return blend8(blend8(a, b, f.x), blend8(c, d, f.x), f.y);
}

// Imported normal, roughness and occlusion images may have arbitrary
// dimensions. Wrap each edge independently, including single-texel axes.
vec3 mapRGB(uint h, vec2 uv) {
    uvec3 m = mipInfo(h, 0u);
    vec2 p = uv * m.xy + 0.5;
    uvec2 b = uvec2(p) % m.xy;
    uvec2 a = mix(b - 1u, m.xy - 1u, equal(b, uvec2(0)));
    uvec2 rows = m.z + uvec2(a.y, b.y) * m.x;
    vec2 f = fract(p);
    vec3 top = mix(vec3(unpackColor(word(rows.x + a.x)).rgb),
                   vec3(unpackColor(word(rows.x + b.x)).rgb), f.x);
    vec3 bottom = mix(vec3(unpackColor(word(rows.y + a.x)).rgb),
                      vec3(unpackColor(word(rows.y + b.x)).rgb), f.x);
    return mix(top, bottom, f.y);
}

vec4 grain(uint base, uint index) {
    uint a = base + index * 4u;
    return uintBitsToFloat(uvec4(word(a), word(a+1), word(a+2), word(a+3)));
}

vec3 shade(uint h, uint kind, vec3 rgb, vec2 uv, uint level, float density,
           vec3 geometric, vec3 tangent, vec3 bitangent) {
    vec3 view = unit(-eyePosition);
    vec3 n = unit(eyeNormal);
    if (dot(n,n) < 0.5) n = geometric;
    if (dot(n,view) < 0.0) n = -n;
    uint source = word(h+2);
    float metallic = uintBitsToFloat(word(h+3));
    float roughness = uintBitsToFloat(word(h+4));
    float response = 1.0, occlusion = 1.0;
    vec2 slope = vec2(0.0);
    if (metallic >= 0.0) {
        uint normalMap = word(h+5), orm = word(h+6), ao = word(h+7);
        if (orm != 0u) {
            vec2 rm = mapRGB(orm, uv).gb / 255.0;
            roughness *= rm.x;
            metallic *= rm.y;
        }
        roughness = max(0.1, roughness);
        if (normalMap != 0u) {
            vec3 v = mapRGB(normalMap, uv) - 127.5;
            slope = v.xy / max(1.0, v.z);
        }
        if (ao != 0u) occlusion = mapRGB(ao, uv).r / 255.0;
    } else {
        metallic = kind == steel ? 0.64 : kind == paint ? 0.13 : 0.0;
        uint relief = word(h+8), tile = word(h+9);
        roughness = 0.7;
        if (tile != 0u) {
            float frequency = kind == scales ? 1024.0 : 2048.0;
            float detail = clamp(1.45 - density * frequency * 0.55, 0.0, 1.0);
            vec4 g = grain(tile, address(ivec2(uv * frequency), uvec2(128)));
            roughness = mix(grain(tile, 0u).w, g.w, detail);
            slope = g.xy * detail;
            if (source == 0u) response = mix(1.0, g.z, detail);
        }
        if (level <= source && relief != 0u) {
            uvec2 size = mipInfo(h, source).xy;
            int packedRelief = int(word(relief + address(ivec2(uv * size), size)));
            vec2 xy = vec2(bitfieldExtract(packedRelief, 0, 8), bitfieldExtract(packedRelief, 8, 8));
            slope += xy * (kind == skin ? 0.0006 : kind == stone ? 0.0022 : 0.0014);
            roughness = clamp(roughness + 0.0016 * bitfieldExtract(packedRelief, 16, 8), 0.24, 0.98);
        }
    }
    n = unit(n + tangent * slope.x + bitangent * slope.y);
    float nl = clamp(dot(n, sun.xyz), 0.0, 1.0);
    float nv = clamp(dot(n, view), 0.03, 1.0);
    vec3 halfway = unit(sun.xyz + view);
    float nh = clamp(dot(n, halfway), 0.0, 1.0);
    float vh = clamp(dot(view, halfway), 0.0, 1.0);
    float a = roughness * roughness;
    float k = (roughness + 1.0) * (roughness + 1.0) * 0.125;
    float denom = nh * nh * (a * a - 1.0) + 1.0;
    float specular = a * a * nl / (4.0 * denom * denom * mix(nv, 1.0, k) * mix(nl, 1.0, k));
    float f = 1.0 - vh;
    f = f * f * f * f * f;
    // Approximate the sky hemisphere from the mission haze. Surfaces
    // facing down receive weaker, warmer reflected ground light.
    float sky = 0.5 - 0.5 * n.y;
    vec3 skyTint = clamp((haze.rgb + 48.0) / (dot(haze.rgb, vec3(0.299,0.587,0.114)) + 48.0),
                         vec3(0.72), vec3(1.28));
    vec3 bounce = mix(vec3(1.05,0.98,0.90), mix(vec3(1.0), skyTint, 0.55), sky);
    vec3 ambient = bounce * (0.72 + 0.44 * sky - 0.15 * sun.w) * occlusion;
    if (kind == skin) nl = 0.19 + 0.81 * nl;
    if (kind == leaf) nl += 0.45 * max(0.0, -dot(n, sun.xyz));
    vec3 diffuse = (ambient + sun.w * nl * 0.86) * (1.0 - 0.39 * metallic);
    vec3 albedo = (rgb / 255.0) * (rgb / 255.0) * response;
    vec3 f0 = mix(vec3(0.04), albedo, metallic);
    vec3 value = diffuse * albedo + sun.w * specular * mix(f0, vec3(1.0), f) * 0.65;
    // Keep polished edges readable in shadow. Occlusion attenuates
    // indirect light only, so a dark AO map cannot subtract sunlight.
    float grazing = 1.0 - nv;
    grazing *= grazing;
    vec3 rim = mix(f0, vec3(1.0), grazing * grazing * (1.0 - nv));
    value += bounce * rim * occlusion * (1.0 - roughness) * (0.04 + 0.12 * metallic);
    // Compress the peak uniformly before the SDR target clips individual
    // channels. Match the diffuse slope at the start of the shoulder.
    float peak = max(value.r, max(value.g, value.b));
    if (peak > 0.72) {
        float excess = peak - 0.72;
        value *= (0.72 + 0.28 * excess / (0.28 + excess)) / peak;
    }
    return clamp(floor(255.0 * sqrt(max(vec3(0), value)) + 0.5), 0.0, 255.0);
}

void main() {
    // Evaluate gradients before visibility discards. The affine Jacobian
    // follows Facet's triangle-wide UV area, independent of view distance.
    vec2 dx = dFdx(texCoord), dy = dFdy(texCoord);
    vec3 e = dFdx(eyePosition), f = dFdy(eyePosition);
    float density = sqrt(abs(determinant(mat2(dFdx(affineUV), dFdy(affineUV)))));
    float z = gl_FragCoord.w;
    if (z <= texelFetch(terrainDepth, ivec2(gl_FragCoord.xy), 0).r) discard;
    if (haze.w > 0.0 && lens.w - gl_FragCoord.y < haze.w * lens.z * z) discard;
    bool foliage = (surface & 0x40000000u) != 0u;
    uint h = surface & 0x3fffffffu;
    vec3 color = vec3(unpackColor(tint).rgb);
    if (foliage) {
        float distance = 1.0 / z;
        if (distance < .15) discard;
        float height = eyeNormal.x;
        if ((surface & 0x80000000u) != 0u) {
            if (distance <= 1.25) discard;
            height *= smoothstep(1.25, 3.0, distance);
        }
        float v = (height - texCoord.y) / (height + .115);
        if (v < 0.0 || v >= 1.0) discard;
        uint x = uint(fract(texCoord.x)*256.0) & 255u;
        uint y = uint(clamp(mix(eyeNormal.y, eyeNormal.z, v)*512.0, 0.0, 511.0));
        uint pixel = word(h + y*256u + x);
        if (pixel == 0x1000000u) discard;
        float coverage = .5*mix(float(tint >> 28u), float((tint >> 24u)&15u), v);
        color = floor(mix(color, vec3(unpackColor(pixel).rgb), coverage) + .5);
    } else if (h != 0u) {
        vec2 uv = fract(texCoord);
        uint kind = word(h+1);
        bool masked = (surface & 0x80000000u) != 0u;
        if (any(isnan(texCoord)) || any(isinf(texCoord))) {
            color = vec3(153, 140, 117);
        } else if (kind == classic) {
            uvec4 c = nearest(h, uv);
            if (masked && c.a < 128u) discard;
            color = vec3(c.rgb);
        } else {
            uvec2 size = mipInfo(h, 0u).xy;
            if (isnan(density) || isinf(density)) density = 1.0;
            float scale = density * sqrt(float(size.x) * float(size.y));
            uint level = uint(log2(max(1.0, 1.15 * scale)));
            uvec4 c = bilinear(mipInfo(h, min(level, word(h)-1u)), uv);
            if (masked && c.a < (level > 0u ? 94u : 128u)) discard;
            float s = determinant(mat2(dx, dy)) < 0.0 ? -1.0 : 1.0;
            color = shade(h, kind, vec3(c.rgb), uv, level, density, unit(cross(f,e)),
                          unit((e * dy.y - f * dx.y) * s), unit((f * dx.x - e * dy.x) * s));
        }
    }
    float fog = clamp(gain.w / z, 0.0, 1.0);
    float faceGain = foliage || (tint >> 24u) == 0u ? 1.0 : float(tint >> 24u) / 160.0;
    vec3 lit = mix(color * gain.xyz * faceGain, haze.xyz, fog);
    outColor = vec4(clamp(floor(lit + 0.5), 0.0, 255.0) / 255.0, 0.0);
    reciprocalDepth = z;
}
