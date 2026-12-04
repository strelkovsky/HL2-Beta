// WorldVertexTransition detail combination, based on SE2007 TextureCombine.
// DETAILMODE is static so ps_2_0 does not need dynamic branching.
float4 CombineWVTDetail(float4 base, float4 detail, float factor)
{
#if DETAILMODE == 0
    base.rgb *= lerp(1.0f, 2.0f * detail.rgb, factor);
#elif DETAILMODE == 1
    base.rgb += factor * detail.rgb;
#elif DETAILMODE == 2
    base.rgb = lerp(base.rgb, detail.rgb, factor * detail.a);
#elif DETAILMODE == 3
    base = lerp(base, detail, factor);
#elif DETAILMODE == 4
    base.rgb = lerp(base.rgb, detail.rgb, factor * (1.0f - base.a));
    base.a = detail.a;
#elif DETAILMODE == 7
    base.rgb *= lerp(1.0f, 2.0f * lerp(detail.r, detail.a, base.a), factor);
#elif DETAILMODE == 8
    base = lerp(base, base * detail, factor);
#elif DETAILMODE == 9
    base.a = lerp(base.a, base.a * detail.a, factor);
#elif DETAILMODE == 11
    base.rgb *= dot(detail.rgb, float3(2.0f / 3.0f, 2.0f / 3.0f, 2.0f / 3.0f));
#endif
    return base;
}
float3 CombineWVTDetailPostLighting(float3 color, float4 detail, float4 control)
{
#if DETAILMODE == 5
    color += control.x * detail.rgb;
#elif DETAILMODE == 6
    color += min(1.0f, max(0.0f, detail.rgb - control.y) * control.z);
#endif
    return color;
}
