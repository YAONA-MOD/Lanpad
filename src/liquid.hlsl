// Screen-space glass, rendered to a premultiplied BGRA surface shared with Direct2D.
cbuffer Params : register(b0) {
    float4 bounds;     // centre, logical width and height
    float4 scene;      // canvas size, corner radius, scale
    float4 light;      // pointer, focus amount, material
    float4 detail;     // target size, mix from folder to expanded glass, highlight strength
    float4 optics;
    float4 finish; // tint, specular gain, dither, bevel depth
};
Texture2D underlay : register(t1);
Texture2D backdrop : register(t0);
SamplerState linearClamp : register(s0);

float4 vs(uint id:SV_VertexID) : SV_POSITION {
    float2 p=float2((id<<1)&2,id&2);
    return float4(p*float2(2,-2)+float2(-1,1),0,1);
}
float bell(float d) {return exp2(-1.442695*d*d);}
float4 ps(float4 pos:SV_POSITION) : SV_TARGET {
    float2 uv=pos.xy/detail.xy;
    float2 halfSize=.5*bounds.zw;
    float2 p=(uv-.5)*bounds.zw;
    float2 at=bounds.xy+p;
    float radius=min(scene.z,min(halfSize.x,halfSize.y));
    // The dock's top contour swells under the magnified icon.
    if(light.w==10&&optics.z>0){
        float2 axis=optics.w==0?float2(0,-1):float2(optics.w==1?1:-1,0);
        float tangent=dot(at-light.xy,axis.yx);
        float swell=bell(tangent/90.)*optics.z;
        float span=dot(halfSize,abs(axis));
        float outset=9*(1-swell);
        p+=axis*outset*.5;halfSize-=abs(axis)*outset*.5;
        radius=min(radius,min(halfSize.x,halfSize.y));
    }
    float2 q=abs(p)-halfSize+radius;
    float2 outer=max(q,0);
    float depth=radius-length(outer)-min(max(q.x,q.y),0);
    float2 normal=sign(p)*(dot(outer,outer)>.0001 ? normalize(outer) :
        (q.x>q.y?float2(1,0):float2(0,1)));
    bool face=light.w==3;
    bool folder=light.w==1;
    bool overlay=light.w>=4;
    bool panel=light.w==2||overlay;
    bool search=light.w==0;
    if(face||folder){
        float2 a=abs(uv*2-1);
        depth=(1-pow(max(.00001,dot(pow(a,4.65),float2(1,1))),1/4.65))*halfSize.x;
        normal=normalize(sign(p)*pow(a,3.65)+.000001);
    }
    // Smoothly transition from the flat surface into a continuous bevel.
    if(!face && !folder){
        float2 d=outer/max(1.,radius);
        float power=light.w==10?2.54:2.28;
        float arc=pow(max(1e-10,dot(pow(d,power),float2(1,1))),1/power);
        depth=radius*(1-arc)-min(max(q.x,q.y),0);
        if(arc>.001)normal=normalize(sign(p)*pow(d,power-1)+.00001);
    }
    bool mist=optics.x==1,clear=optics.x==0;
    float liquid=mist?.48:clear?.78:1.22;
    float alpha=saturate(depth/max(.001,fwidth(depth))+.5);
    if(alpha<.001)return 0;
    float2 relative=(light.xy-bounds.xy)/halfSize;
    float2 cursor=clamp(relative,-1.0,1.0);
    float nearLight=bell(length(relative)*.67);
    float2 fromPointer=normalize(light.xy-at+float2(.01,-.02));
    // The key light skims the bevel. The softbox reflection follows the cursor.
    float2 key=normalize(float2(-.58,-.86)+cursor*.59);
    float top=saturate(.5-.45*normal.y-.24*normal.x);
    float keyDot=dot(key,normal);
    float grazing=.14+.72*pow(abs(keyDot),4.)+.62*nearLight*max(0,dot(fromPointer,normal));
    float thickness=overlay?(light.w==4?11.:9.):panel?lerp(7.,24.,detail.z):search?7.:8.;
    thickness*=finish.w;
    float u=saturate(depth/thickness);
    float edge=1-u;
    float rim=bell((depth-.66)/.56);
    float fresnel=pow(1-sqrt(saturate(1-edge*edge)),2.);
    float keyArc=bell((dot(normal,key)-.85)*4.6);
    float catchLight=bell(length((light.xy-at)/float2(96,86)));
    float inner=bell((depth-2.4)/1.45);
    float highlight=bell(length((uv-float2(.36,.025)-cursor*float2(.33,.15))*float2(1.7,4.8)));
    float ribbon=bell((uv.x+.55*uv.y-.49-.4*cursor.x-.15*cursor.y)*5.);
    float pool=bell(length((light.xy-at)/float2(132.,98.)));
    if(face){
        float2 refUV=(at-normal*edge*5+cursor*3)/scene.xy;
        float3 env=backdrop.SampleLevel(linearClamp,refUV,0).rgb;
        float a=alpha*saturate((rim*grazing*.70+inner*.078+highlight*.16+ribbon*.094+.1*edge)*light.z*finish.y);
        return float4(lerp(float3(.92,.98,1.),env,.23*edge)*a,a);
    }
    // 曲面边缘采样另一侧的背景，中心保持清澈。色散限于最外侧几像素。
#ifdef SOFT
    // Approximate only the refraction curve on WARP. Keep the same Fresnel rim.
    float bend=scene.w*liquid*edge*(.37+.60*edge*edge)*(1.27+.17*nearLight+.18*dot(normal,cursor));
#else
    float surface=asin(saturate(edge)*.96);
    float bend=scene.w*liquid*tan(surface-asin(sin(surface)/1.48))*(1.27+.17*nearLight+.18*dot(normal,cursor));
#endif
    // 指针掠过时，曲面沿切线牵动折射，中心保持稳定。
    float2 tangent90=float2(-normal.y,normal.x);
    float drag90=dot(tangent90,cursor)*edge*liquid*pool;
    float2 ray=normal*(thickness*bend)+tangent90*(2.7*drag90);
    float2 st=(at-ray-p*(.022+.018*nearLight)+cursor*2.4)/scene.xy;
    float3 col=backdrop.SampleLevel(linearClamp,st,0).rgb;
    float3 sharp=underlay.SampleLevel(linearClamp,st,0).rgb;
    float contrast=saturate(length(sharp-col)*1.7);
    float layer=(mist?.007:clear?.135:.031)*(1-.82*contrast);
    float3 reflection=col;
    col=lerp(col,sharp,layer+(1-layer)*liquid*.39*edge);
    [branch] if(edge>0.02){
        float2 bounce=(at+normal*(5+edge*13)+cursor*float2(14,9))/scene.xy;
        reflection=underlay.SampleLevel(linearClamp,bounce,0).rgb;
#ifndef SOFT
        float2 delta=normal*(1.36*scene.w*liquid*edge/scene.xy);
        col.r=lerp(col.r,underlay.SampleLevel(linearClamp,st+delta,0).r,.53*edge);
        col.b=lerp(col.b,underlay.SampleLevel(linearClamp,st-delta,0).b,.53*edge);
#endif
    }
    col=lerp(col,reflection,saturate((.22*fresnel+.12*edge*keyArc)*liquid));
    float lum=dot(col,float3(.22,.70,.08));
    col=lerp(lum.xxx,col,1.24);
    float3 ice=lerp(float3(.84,.95,1),float3(.53,.69,.97),saturate(.31*uv.x+.69*uv.y));
    float f=folder?.245:(search?.088+.028*light.z:lerp(.27,.103,detail.z));
    float dim=panel?.36*detail.z:(search?.14:.022);
    if(overlay){
        f=.042+.048*(1-uv.y);
        dim=(light.w==4?.385:.442)-.19*edge;
    }
    // 亮色壁纸压低透射亮度，避免白色标签被洗掉。
    dim+=smoothstep(.32,.87,lum)*(overlay?.34:folder?.07:.32);
    dim+= (.55-detail.w)*.78+contrast*(overlay?.09:.025)*(1-edge);
    dim+=(mist?.068:clear?-.085:0)+optics.y;
    if(!folder)dim=max(dim,smoothstep(.34,.92,lum)*.62-.03);
    f+=mist?.052:clear?-.025:0;
    col=lerp(col,float3(.018,.036,.096),saturate(dim));
    col=lerp(col,ice,f);
    float gloss=highlight*(folder?.12:.042)+.018*bell(uv.y*6)+.025*pool;
    gloss+=ribbon*(folder?.056:.019)+bell((depth-3.)/3.)*.04*top;
    float sweep=bell((uv.x+.34*uv.y-.58-dot(cursor,float2(.51,.18)))*8);
    gloss=(gloss+.055*sweep*edge+.054*pool*edge)*liquid;
    // Reflected light inside the lower bevel stays separate from the outer glint.
    float echo=bell((depth-thickness*(.50+.10*keyDot))/(1.22*finish.w));
    float3 tint=finish.x==1?float3(.38,.72,1.):finish.x==2?float3(.74,.52,1.):
                finish.x==3?float3(.35,.96,.78):float3(1.,.63,.39);
    if(finish.x>0)col=lerp(col,tint,(.067+.10*edge+.028*pool)*(1-.45*lum));
    col+=(gloss+.044*echo*(1-top)*(.55+pool))*finish.y*(1-col);
    if(overlay)col*=1-.19*smoothstep(.36,.60,dot(col,float3(.22,.70,.08)))*(1-edge);
    col*=1-.09*bell((u-.54)/.26)*(1-top*.85);
    float caustic=bell((u-.73)/.22)*edge*(.10+.15*(1-top)+.11*pool);
    float spec=rim*(.115+grazing*.58+.23*keyArc)+inner*(top*.047+.04*pool)+.58*caustic;
    float streak=bell((depth-(2.9+1.25*keyDot))/.97);
    spec+=liquid*(.052*streak*(1-top)+.37*rim*catchLight+.092*sweep*inner);
    // 内沿反光随指针掠过曲面，亮度只集中在倒角，正文区不泛白。
    float glint=bell((depth-(1.75+.85*keyDot))/.68)*saturate(.48+.52*keyDot);
    float split=bell((u-.63)/.17)*saturate(-keyDot)*(.18+.82*pool);
    col+=float3(.068,.112,.145)*split*liquid*finish.y*(1-col);
    spec+=.24*fresnel+.16*light.z*rim+.18*glint*(.32+.68*sweep+.85*catchLight)*liquid;
    // 亮面与背光面的双层透射，避免把白色光晕铺到文字上。
    float arc90=bell((u-.38-.11*keyDot)*7.0)*saturate(.5-.5*keyDot);
    float lens90=liquid*finish.y*(.28+.72*pool)*edge;
    col+=float3(.055,.19,.27)*arc90*lens90*(1-col);
    spec+=liquid*(.12*inner*keyArc+.16*echo*pool*sweep);
    float3 pearly=lerp(float3(.95,.986,1.),saturate(reflection*1.55+.34),.32*edge);
    col=lerp(col,pearly,saturate(spec*finish.y*(.65+.30*liquid)));
    // Static screen grain without temporal noise or a noise texture.
    float noise=frac(52.982*frac(dot(floor(pos.xy),float2(.06711056,.00583715))))-.5;
    col+=noise*finish.z*.022;
    return float4(saturate(col)*alpha,alpha);
}
