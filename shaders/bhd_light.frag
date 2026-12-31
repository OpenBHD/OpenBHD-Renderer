#version 450
#extension GL_EXT_samplerless_texture_functions : require
layout(set=1,binding=0) uniform texture2D scene;
layout(set=1,binding=1) uniform texture2D depthMap;
layout(push_constant) uniform Camera {
    vec2 scale;
    float projection;
    float offset;
    ivec2 viewport;
    uvec2 frame;
    mat4 inverseView;
    vec4 sun;
} camera;
layout(location=0) out vec4 light;
ivec2 size = camera.viewport;
ivec2 safe(ivec2 p) { return clamp(p,ivec2(0),size-1); }
float zAt(ivec2 p) { return texelFetch(depthMap,safe(p),0).r; }
vec3 position(ivec2 p, float z) {
    float d = camera.offset / max(camera.projection - z,0.00001);
    return vec3((vec2(p)+0.5-0.5*size)*camera.scale,1.0)*d;
}
vec3 delta(ivec2 p, ivec2 dir, vec3 c) {
    vec3 a = position(p+dir,zAt(p+dir))-c;
    vec3 b = c-position(p-dir,zAt(p-dir));
    return abs(a.z)<abs(b.z)?a:b;
}
void main(){
    ivec2 p = 2*ivec2(gl_FragCoord.xy);
    if(p.x>=size.x) { light=vec4(0); return; }
    float z = zAt(p);
    vec3 c = position(p,z);
    // The near tenth of the depth buffer belongs to first-person models.
    // Reconstruct derivatives on the same side of silhouette discontinuities.
    vec3 n = cross(delta(p,ivec2(0,2),c),delta(p,ivec2(2,0),c));
    n *= inversesqrt(max(dot(n,n),1e-15));
    float radius = clamp(1.5/(camera.scale.y*c.z),4.0,48.0);
    float ao=0.0;
    float skyVisibility=0.;
    vec2 v=vec2(0.8660254,0.5);
    for(int i=0;i<12;++i){
        v=mat2(-0.737369,0.675490,-0.675490,-0.737369)*v;
        float t=(float(i)+1.0)/12.0;
        ivec2 q=safe(p+ivec2(round(v*(2.0+t*t*radius))));
        float sampleZ=zAt(q);
        vec3 diff=position(q,sampleZ)-c;
        float d2=dot(diff,diff);
        float facing=dot(n,diff)*inversesqrt(max(d2,1e-6));
        if(sampleZ>0.1)
            ao+=max(0.0,facing-0.09)*(1.0-smoothstep(0.15,4.0,d2));
        skyVisibility += smoothstep(.99985, .99998, sampleZ);
    }
    ao *= float(z>0.1 && z<0.99996)*(1.0-smoothstep(45.,115.,c.z));
    // March a short ray toward the active directional light. Limit hit
    // thickness to reject foreground silhouettes and ignore the viewmodel.
    float ndl=dot(n,camera.sun.xyz);
    float shadow=0.;
    float receiver=smoothstep(.06,.35,ndl)*(1.-smoothstep(35.,78.,c.z));
    if(z>.1 && receiver>0. && camera.sun.w>0.){
        float stepLength=clamp(camera.scale.y*c.z*1.8,.024,.155);
        for(int i=1;i<=12;++i){
            vec3 q=c+camera.sun.xyz*(stepLength*float(i));
            if(q.z<.2)break;
            ivec2 uv=ivec2(.5*size+q.xy/(q.z*camera.scale));
            if(any(lessThan(uv,ivec2(0))) || any(greaterThanEqual(uv,size)))break;
            float sz=zAt(uv);
            float diff=q.z-position(uv,sz).z;
            float hit=smoothstep(.32,.85,diff/stepLength)*(1.-smoothstep(.23,.62,diff));
            if(sz>.1)shadow=max(shadow,hit*(1.-float(i)*.051));
        }
    }
    light=vec4(min(.56,ao*.23),shadow*receiver,skyVisibility/12.,.5+.5*ndl);
}
