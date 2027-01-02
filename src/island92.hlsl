// Shared with the attached search. Keep in sync with Shape::depth and
// Shape::neckDepth. Only the antialiased contour has fractional opacity.
#include "liquid.hlsl"

float4 islandPS(float4 pos : SV_POSITION) : SV_TARGET {
    float2 p = pos.xy / scene.y;
    float2 halfSize = float2(bounds.y, bounds.z * .5);
    float2 q = abs(p - float2(bounds.x, halfSize.y)) - halfSize + bounds.w;
    float depth = bounds.w - length(max(q, 0.)) - min(0., max(q.x, q.y));
    float3 accent = optics.rgb;
    if (detail.z > 0.) {
        float2 d = p - float2(detail.x, optics.w);
        float r = detail.z;
        float drop = r - length(float2(max(0., abs(d.x) - detail.y + r), d.y));
        float k = finish.w * saturate(1. - d.y*d.y / max(r*r, 1e-8));
        float bridge = max(k - abs(depth - drop), 0.);
        float3 task = fmod(floor(detail.w / float3(65536.,256.,1.)),256.) / 255.;
        accent = lerp(accent, task, smoothstep(-6., 6., drop-depth));
        depth = max(depth,drop) + bridge*bridge*.25 / max(k,.0001);
    }
    float coverage = saturate(depth * scene.y + .5);
    float rim = saturate(1.35 - depth * scene.y);
    float3 keyline = .105 + .13 * saturate(accent);
    return float4(keyline * rim, 1.) * coverage;
}
