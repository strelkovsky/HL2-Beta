const mat3 bumpBasis = mat3(vec3(0.81649658, 0.0, 0.57735027),
                           vec3(-0.40824829, 0.70710678, 0.57735027),
                           vec3(-0.40824829, -0.70710678, 0.57735027));

struct Light
{
    vec4 colorType, originRange, directionPower, attenuationCone, outer;
};
struct LightSet
{
    vec4 ambient[6];
    Light lights[4];
};
layout(std430, binding = 10) readonly buffer Lighting { LightSet sets[]; };

// Convert the baked vertex color back to linear space before accumulating
// StudioRender's ambient cube and local lights (common_vs_fxc.h, DoLighting).
vec3 studioLinear(uint id, vec3 world, vec3 N, vec3 geometric, vec3 baked, float overbright)
{
    vec3 n2 = N * N;
    vec3 sum = sets[id].ambient[N.x < 0 ? 1 : 0].rgb * n2.x
             + sets[id].ambient[N.y < 0 ? 3 : 2].rgb * n2.y
             + sets[id].ambient[N.z < 0 ? 5 : 4].rgb * n2.z;
    sum += pow(baked * overbright, vec3(2.2));
    for (int i = 0; i < 4; ++i)
    {
        Light l = sets[id].lights[i];
        int type = int(l.colorType.w);
        if (type == 0) continue;
        vec3 L = -l.directionPower.xyz;
        float scale = 1.0;
        if (type != 2)
        {
            L = l.originRange.xyz - world;
            float d = length(L);
#ifdef FRAGMENT_LIGHTING
            if (l.originRange.w > 0 && d > l.originRange.w) continue;
#endif
            L /= max(d, 1e-5);
            float denom = dot(l.attenuationCone.xyz, vec3(1, d, d * d));
            scale = denom > 0 ? 1.0 / denom : 1.0;
            if (type == 3)
            {
                float cone = dot(-L, l.directionPower.xyz) - l.outer.x;
                if (cone <= 0) continue;
                float width = max(l.attenuationCone.w - l.outer.x, 1e-6);
                scale *= pow(min(cone / width, 1.0), max(l.directionPower.w, 0.0));
            }
        }
        float cosine = dot(L, N);
        float diffuse = max(cosine, 0.0);
        if ((flags.y & 128u) != 0u)
        {
            float halfLambert = clamp(0.5 * cosine + 0.5, 0.0, 1.0);
            diffuse = halfLambert * halfLambert;
        }
        vec3 direct = l.colorType.rgb * (diffuse * scale);
#ifdef FRAGMENT_LIGHTING
        // StudioRender chooses and reorders a local light set per model.
        // Match by world position and type, never by its transient slot.
        if (type != 2 && scale > 0.0)
        for (int j = 0; j < int(maps.control.x); ++j)
        {
            Source s = maps.sources[j];
            if (s.params.z == 0.0 || (type == 3) != (s.directionCone.w > -1.0)) continue;
            if (distance(s.originRange.xyz, l.originRange.xyz) > 0.01) continue;
            float peak = max(direct.r, max(direct.g, direct.b));
            direct *= shadowVisibility(j, world, geometric, L) / max(1.0, peak / pow(overbright, 2.2));
            break;
        }
#endif
        sum += direct;
    }
    return sum;
}

vec3 studioGamma(vec3 sum, float overbright)
{
    // Source bounds the incoming light before modulating albedo. Normalize
    // all channels together so a bright flashlight retains the material hue.
    vec3 gamma = pow(max(sum, vec3(0)), vec3(1.0 / 2.2));
    return gamma / max(overbright, max(gamma.r, max(gamma.g, gamma.b)));
}
