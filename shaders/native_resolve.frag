#version 450
layout(set=2,binding=0) uniform sampler2D source;
layout(set=3,binding=0,std140) uniform Samples { int side; };
layout(location=0) out vec4 outputColor;

vec3 decode(vec3 c) {
    return mix(pow((c+0.055)/1.055, vec3(2.4)), c/12.92, lessThanEqual(c,vec3(.04045)));
}
vec3 encode(vec3 c) {
    return mix(1.055*pow(c,vec3(1.0/2.4))-.055,c*12.92,lessThanEqual(c,vec3(.0031308)));
}
void main() {
    ivec2 first = ivec2(gl_FragCoord.xy)*side;
    uvec3 linear = uvec3(0);
    for (int j=0; j<side; ++j)
        for (int i=0; i<side; ++i)
            linear += uvec3(decode(texelFetch(source, first+ivec2(i,j), 0).rgb)*65535.0+0.5);
    uint n = uint(side*side);
    outputColor = vec4(encode(vec3((linear+n/2u)/n)/65535.0),0);
}
