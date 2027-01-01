// Share the launcher's fullscreen triangle, premultiplied surface and sampler.
#include "liquid.hlsl"

// The top two shoulders curve *out* into the bezel. There is deliberately no
// horizontal highlight across the screen edge. Match Shape::span.
float islandDepth(float2 p, float w, float h, float r, float shoulder) {
    float x = abs(p.x);
    if (p.y < shoulder) {
        float2 v = float2(min(x-w-shoulder,0.),p.y-shoulder);
        return min(length(v)-shoulder, w+shoulder-x);
    }
    float2 d = float2(x-w+r, p.y-h+r);
    float2 q = max(d,0.)/r;
    float arc = pow(max(1e-10, dot(pow(abs(q),2.5),float2(1,1))),.4);
    return r*(1-arc)-min(max(d.x,d.y),0.);
}
float4 islandPS(float4 pos:SV_POSITION) : SV_TARGET {
    float2 frag = pos.xy / scene.y;
    float2 p = frag - float2(bounds.x,0.);
    float w=bounds.y, h=bounds.z;
    float depth=islandDepth(p,w,h,bounds.w,scene.x);
    float weight=0.;
    // 正值表示内部。把平滑并集限制在水滴的中腰，靠近屏幕上缘时不会粘成一片。
    if (detail.z>0.) {
        float2 d=frag-float2(detail.x,optics.w);
        float r=detail.z;
        float drop=r-length(float2(max(0.,abs(d.x)-detail.y+r),d.y));
        float k=finish.w*saturate(1.-d.y*d.y/max(r*r,1e-8));
        float join=max(k-abs(depth-drop),0.);
        weight=smoothstep(-9.,9.,drop-depth)*smoothstep(4.,16.,r);
        depth=max(depth,drop)+join*join*.25/max(k,.0001);
    }
    float2 norm = -float2(ddx(depth),ddy(depth))*scene.y;
    float coverage = saturate(depth*scene.y+.5);
    if(coverage<.001) return 0;
    norm=normalize(norm+float2(.00001,0));
    float open=scene.z;
    if (detail.z>0.) {
        float2 local=frag-float2(detail.x,optics.w-detail.z);
        p=lerp(p,local,weight);
        w=lerp(w,detail.y,weight);
        h=lerp(h,detail.z*2.,weight);
        open*=1.-weight;
    }
    float thickness=min(h*.41,lerp(5.5,12.,open));
    float u=saturate(depth/thickness);
    float edge=1.-u;
    float glancing=pow(1.-sqrt(saturate(1.-edge*edge)),2.);
    float2 bend=norm*edge*(1.25+5.*open)*sin(u*2.65);
    float2 uv=(p-bend)/float2(2*w,h)+float2(.5,0);
    float2 lamp=(frag-light.xy)/float2(110,85);
    float pool=bell(length(lamp))*light.z;
    float facing=dot(norm,normalize(float2(-.55,-.85)));
    float rim=bell((depth-.78/scene.y)/(.79/scene.y));
    float caustic=bell((depth-2.1)/1.19);
    float reflection=bell((depth-thickness*(.6-.17*facing))/1.5);
    float sweep = bell((uv.x+.29*uv.y-.36-.30*(light.x/bounds.x-1.))*6.);
    float3 pigment=lerp(finish.rgb,optics.rgb,saturate(1.12-uv.x+.13*uv.y));
    float halo = bell(length((uv-float2(.15,.18))*float2(2.3,1.9)));
    if (detail.z>0.) {
        float3 color=fmod(floor(detail.w/float3(65536.,256.,1.)),256.)/255.;
        pigment=lerp(pigment,color*lerp(.35,.95,saturate(uv.x+.13*uv.y)),weight);
    }
    float3 ink=lerp(float3(.055,.062,.083),float3(.026,.031,.049),saturate(uv.y));
    float strength=lerp(scene.w,.44,weight);
    float3 col=ink + pigment*(.048+.34*halo+.06*bell((uv.x-1.)*3.)) * strength;
    float pool2=bell(length((uv-float2(.90,.91))*float2(2.8,2.4)));
    col+=.105*lerp(finish.rgb,pigment,weight)*strength*pool2;
    col += (1-uv.y)*float3(.039,.044,.053) + .029*pool + .023*bell(uv.y*4.3);
    col += pigment*(reflection*.06 + caustic*.07 + .06*edge)*strength;
    col *= 1-.13*bell((u-.53)/.24);
    float facet=bell(length((uv-float2(.07,.84))*float2(7,3)))+
                bell(length((uv-float2(.93,.13))*float2(7,4)));
    float spec = rim*(.21+.24*facing*facing+.27*pool+.17*sweep+.31*facet)+.16*glancing;
    spec += caustic*(.042+.05*pool)+reflection*(.009+.018*sweep+.035*facet);
    spec += .032*bell((uv.y-.97)*26.)*bell((uv.x-.5)*3.);
    float grain=frac(52.982*frac(dot(floor(pos.xy),float2(.06711,.005838))))-.5;
    col+=grain*.008;
    col+=spec*float3(.87,.95,1.)*(detail.z>0.?1.:detail.w);
    float opacity=coverage*saturate(lerp(.89,.806,open)+spec*.45+light.w);
    return float4(saturate(col)*opacity,opacity);
}
