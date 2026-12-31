#version 450
#extension GL_EXT_samplerless_texture_functions : require
layout(set=1,binding=0) uniform texture2D hdr;
layout(push_constant) uniform Camera {
    vec2 scale;
    float projection;
    float offset;
    ivec2 viewport;
    uvec2 frame;
    mat4 inverseView;
    vec4 sun;
} camera;
layout(location=0) out vec4 outputColor;

float luminance(vec3 c) { return dot(c,vec3(.2126,.7152,.0722)); }
void main() {
    ivec2 p=ivec2(gl_FragCoord.xy);
    vec4 src=texelFetch(hdr,p,0);
    ivec2 size=textureSize(hdr,0);
    // The scope camera is packed immediately alongside the main scene.
    // Keep bright texels from spilling across the split.
    ivec2 lo=ivec2(0),hi=size-1;
    if(p.x>=camera.viewport.x) {
        if (p.y >= size.x-camera.viewport.x) {
            outputColor=vec4(0.);
            return;
        }
        lo.x=camera.viewport.x;
        hi.y=min(hi.y,size.x-camera.viewport.x-1);
    } else {
        hi.x=camera.viewport.x-1;
    }
    vec3 scatter=vec3(0.);
    vec2 dir=vec2(1.,0.);
    float radius=clamp(camera.viewport.y*.013,5.,23.);
    for(int k=0;k<12;++k) {
        dir=mat2(-.737369,.675490,-.675490,-.737369)*dir;
        float t=(float(k)+.5)/12.;
        ivec2 offset=ivec2(round(dir*(1.+radius*t*t)));
        vec3 sampleRGB=texelFetch(hdr,clamp(p+offset,lo,hi),0).rgb;
        float bright=smoothstep(.53,1.22,luminance(sampleRGB));
        scatter+=min(sampleRGB,vec3(2.5))*bright*(1.-.55*t);
    }
    vec3 rgb=max(src.rgb+scatter*(.125/12.),vec3(0.));
    // Preserve diffuse midtones and gradually compress specular light
    // above the shoulder. Map the peak uniformly to avoid hue shifts.
    float peak=max(rgb.r,max(rgb.g,rgb.b));
    float excess=max(peak-.62,0.);
    rgb*=1.-excess*excess/((.38+excess)*max(.0001,peak));
    vec3 c=sqrt(max(rgb,vec3(0.)));
    float y=luminance(c);
    float middle=4.*y*(1.-y);
    c+=middle*mix(vec3(-.016,-.002,.012),vec3(.014,.005,-.008),smoothstep(.2,.78,y));
    c=mix(vec3(luminance(c)),c,1.026);
    c+=.5*(c-.51)*c*(1.-c);
    c-=middle*.043*smoothstep(.15,.47,y);
    outputColor=vec4(clamp(c,0.,1.),src.a);
}
