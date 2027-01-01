#version 450
#extension GL_EXT_samplerless_texture_functions : require
layout(set=1,binding=0) uniform texture2D scene;
layout(set=1,binding=1) uniform texture2D depthMap;
layout(set=1,binding=2) uniform texture2D lightMap;
layout(set=1,binding=3) uniform texture2D materials;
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
ivec2 size=textureSize(scene,0);
float luma(vec3 c) { return dot(c,vec3(.2126,.7152,.0722)); }
vec3 normalized(vec3 x) { return x*inversesqrt(max(dot(x,x),1.e-12)); }
vec3 worldDirection(vec3 v) { return mat3(camera.inverseView)*(v*vec3(1,-1,1)); }

// Wrap bilinear taps inside one isolated 512-pixel quadrant.
// No cross-material bleeding at tile boundaries or nonuniform UV gradients.
vec4 surface(ivec2 origin, vec2 uv) {
    vec2 t=uv*512.-.5;
    ivec2 ij=ivec2(floor(t));
    vec2 f=fract(t);
    ivec2 a=origin+(ij&511), b=origin+((ij+1)&511);
    vec4 aa=texelFetch(materials,a,0);
    vec4 ab=texelFetch(materials,ivec2(a.x,b.y),0);
    vec4 ba=texelFetch(materials,ivec2(b.x,a.y),0);
    vec4 bb=texelFetch(materials,b,0);
    return mix(mix(aa,ba,f.x),mix(ab,bb,f.x),f.y);
}

struct Grain {
    vec3 normal;
    float roughness;
    float height;
};

// Blend surface slopes instead of absolute normals so a flat sample is
// neutral on every axis, including opposite walls and steep inclines.
Grain triplanar(ivec2 tile,vec3 p,vec3 n,float amplitude) {
    vec3 w=n*n;
    w*=w;
    w/=max(dot(w,vec3(1)),1.e-6);
    vec4 x=surface(tile,p.zy);
    vec4 y=surface(tile,p.xz);
    vec4 z=surface(tile,p.xy);
    vec3 slope=w.x*vec3(0,x.g-.5,x.r-.5)
             + w.y*vec3(y.r-.5,0,y.g-.5)
             + w.z*vec3(z.r-.5,z.g-.5,0);
    vec2 rh=w.x*x.ba+w.y*y.ba+w.z*z.ba;
    vec3 bump=slope-n*dot(n,slope);
    return Grain(normalized(n+2.*amplitude*bump),clamp(rh.x,.29,.97),rh.y-.5);
}

// GGX with correlated Smith visibility. Keep a wide minimum lobe
// because legacy depth carries no subpixel geometric roughness.
vec3 specular(vec3 n,vec3 v,vec3 l,vec3 f0,float roughness) {
    vec3 h=normalized(v+l);
    float nv=max(dot(n,v),.001), nl=max(dot(n,l),0.);
    float nh=clamp(dot(n,h),0.,1.), vh=clamp(dot(v,h),0.,1.);
    float a=roughness*roughness, a2=a*a;
    float d=nh*nh*(a2-1.)+1.;
    float distribution=a2/(3.14159*d*d);
    float visibility=.5/max(nl*sqrt(nv*nv*(1.-a2)+a2)+nv*sqrt(nl*nl*(1.-a2)+a2),.001);
    vec3 f=f0+(1.-f0)*pow(1.-vh,5.);
    return f*(nl*distribution*visibility);
}

void main() {
    ivec2 p=ivec2(gl_FragCoord.xy);
    vec4 base=texelFetch(scene,p,0);
    float z=texelFetch(depthMap,p,0).r;
    float depth=camera.offset/max(camera.projection-z,.00001);
    vec3 ray=vec3((vec2(p)+.5-.5*camera.viewport)*camera.scale,1.);
    vec3 worldRay=worldDirection(ray);
    vec3 worldPos=worldRay*depth+camera.inverseView[3].xyz;
    vec3 dx=dFdx(worldPos),dy=dFdy(worldPos);
    float footprint=max(length(dx),length(dy));
    bool lens=p.x>=camera.viewport.x;
    int lensSide = size.x - camera.viewport.x;
    if (lens && p.y >= lensSide) {
        outputColor = vec4(0.);
        return;
    }
    vec3 c=base.rgb;
    // Bounded detail recovery before SMAA. Keep the two cameras separate.
    ivec2 lo=ivec2(lens?camera.viewport.x:0,0);
    ivec2 hi=lens?ivec2(size.x-1,lensSide-1):camera.viewport-1;
    vec3 n0=texelFetch(scene,max(p-ivec2(0,1),lo),0).rgb;
    vec3 s0=texelFetch(scene,min(p+ivec2(0,1),hi),0).rgb;
    vec3 w0=texelFetch(scene,max(p-ivec2(1,0),lo),0).rgb;
    vec3 e0=texelFetch(scene,min(p+ivec2(1,0),hi),0).rgb;
    float edge=max(abs(luma(n0-s0)),abs(luma(e0-w0)));
    c+=clamp((c-.25*(n0+s0+w0+e0))*.42,vec3(-.035),vec3(.035))*(1.-smoothstep(.1,.31,edge));
    c=clamp(c,0.,1.);
    float y=luma(c);
    // The input is a lit SDR game frame. Reconstruct linear scene light
    // conservatively to retain existing shadows and original night levels.
    vec3 rgb=c*c;
    if(!lens && z>.1) {
        float sky=smoothstep(.99985,.99998,z);
        vec4 illumination=vec4(0);
        float weight=0.;
        // Half-resolution shading can miss thin foreground geometry.
        // Reject unrelated surfaces in view metres before normalizing.
        float tolerance=clamp(4.*depth*max(abs(camera.scale.x),abs(camera.scale.y)),.12,1.5);
        for(int j=-1;j<=1;++j) for(int i=-1;i<=1;++i) {
            ivec2 q=clamp((p>>1)+ivec2(i,j),ivec2(0),(camera.viewport-1)>>1);
            float sampleZ=texelFetch(depthMap,2*q,0).r;
            float dz=abs(camera.offset/max(camera.projection-sampleZ,.00001)-depth);
            vec2 dist=vec2(2*q-p);
            float k=(1.-smoothstep(.25*tolerance,tolerance,dz))/(1.+.16*dot(dist,dist));
            if(sampleZ<=.1) k=0.;
            illumination+=k*texelFetch(lightMap,q,0);
            weight+=k;
        }
        // Use neutral diffuse response when every tap was rejected.
        vec4 neutral=vec4(0.,0.,sky,.71);
        illumination=mix(neutral,illumination/max(weight,.00001),smoothstep(0.,.4,weight));
        float sun=clamp(camera.sun.w,0.,1.);
        vec3 v=-normalized(worldRay);
        vec3 l=normalized(worldDirection(camera.sun.xyz));
        float ao=min(.62,illumination.r*1.24);
        float shadow=clamp(illumination.g,0.,1.)*sun;
        float facing=clamp(2.*illumination.a-1.,0.,1.);
        vec3 warmth=vec3(1.,.865,.69);
        rgb*=1.-ao*vec3(1.,.94,.83);
        rgb*=1.-shadow*vec3(.55,.47,.36);
        rgb*=1.+(facing-.42)*sun*(1.-sky)*vec3(.22,.17,.12);

        // Approximate classes from the available depth and chroma. The
        // viewmodel has its own projection, so never pin world grain to it.
        if(depth<62. && footprint<.12 && sky<.05) {
            vec3 n=normalized(cross(dx,dy));
            n*=dot(n,v)<0.?-1.:1.;
            float horizontal=abs(n.y);
            float chroma=max(c.r,max(c.g,c.b))-min(c.r,min(c.g,c.b));
            bool sand=horizontal>.61 && c.r>c.b+.028;
            bool textile=!sand && c.g>c.b+.035 && c.g>c.r*.89 && ! (horizontal>.87);
            bool metal=!sand && !textile && chroma<.082 && y<.39 && depth<13.;
            ivec2 tile=512*ivec2(int(!sand&&!metal),int(textile||metal));
            // Fade toward the average material before fine details alias.
            float period=sand?7.5:metal?2.4:textile?2.8:5.;
            float fade=(1.-smoothstep(1.2,4.1,footprint*512./period))
                      *(1.-smoothstep(28.,62.,depth))*smoothstep(.025,.19,y);
            if(fade>.01) {
                Grain g=triplanar(tile,worldPos/period,n,fade*(sand?.66:.48));
                float nl=clamp(dot(g.normal,l),0.,1.);
                float high=nl-clamp(dot(n,l),0.,1.);
                float direct=sun*(1.-shadow)*(1.-ao);
                rgb*=1.+fade*(sand?.54:.34)*clamp(g.height,-.4,.4);
                rgb*=1.+warmth*high*direct*.62;
                vec3 f0=metal?mix(vec3(.048),rgb,.38):vec3(textile?.027:.04);
                float rough=mix(.85,g.roughness,fade);
                vec3 glint=specular(g.normal,v,l,f0,rough);
                rgb+=warmth*direct*fade*min(glint,vec3(.42))*(metal?.78:.35);
            }
        }
        float haze=smoothstep(32.,230.,depth)*(1.-sky);
        float ambient=smoothstep(.025,.50,y);
        rgb=mix(rgb,vec3(.40,.51,.66)*ambient*ambient,haze*.21);
        float toward=clamp(dot(-v,l),0.,1.);
        float glare=pow(toward,14.)*.11+pow(toward,206.)*1.65;
        rgb+=warmth*glare*sun*(sky+.32*haze)*(.74+.26*illumination.b);
        rgb*=1.+sky*vec3(-.26,-.09,.08)*smoothstep(.10,.48,y);
    }
    // Restore a little headroom to near-white highlights. Keep the
    // narrow scope view in the same display transform as the wide view.
    rgb*=1.+.65*smoothstep(.84,1.,y);
    outputColor=vec4(max(rgb,vec3(0)),base.a);
}
