#version 450
layout(binding = 0) uniform sampler2D baseTexture;
layout(binding = 1) uniform sampler2D lightmap;
layout(binding = 2) uniform sampler2D normalTexture;
layout(binding = 3) uniform samplerCube environment;
layout(binding = 4) uniform sampler2D reflectionMask;
layout(binding = 5) uniform sampler2D detailTexture;
layout(binding = 6) uniform sampler2D secondBase;
layout(binding = 9) uniform sampler2D floorDepth;
layout(location = 0) in vec4 color;
layout(location = 1) in vec4 uv;
layout(location = 2) flat in vec2 lighting;
layout(location = 3) in vec4 bumpMaskUV;
layout(location = 4) in vec3 toEye;
layout(location = 5) in vec3 worldNormal;
layout(location = 6) in vec3 worldS;
layout(location = 7) in vec3 worldT;
layout(location = 8) in vec2 stepAndBlend;
layout(location = 9) flat in vec4 envTint;
layout(location = 10) flat in vec4 envControl;
layout(location = 11) flat in vec4 selfTint;
layout(location = 12) flat in vec4 detail;
layout(location = 13) flat in uvec4 flags;
layout(location = 14) in float clipHeight;
layout(location = 15) flat in vec2 projectionZW;
layout(location = 16) flat in uint lightSet;
layout(location = 0) out vec4 outputColor;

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

// Source stores three directional samples to the right of the flat lightmap.
const mat3 bumpBasis = mat3(vec3(0.81649658, 0.0, 0.57735027),
                           vec3(-0.40824829, 0.70710678, 0.57735027),
                           vec3(-0.40824829, -0.70710678, 0.57735027));

vec3 unit(vec3 v, vec3 fallback)
{
    return dot(v, v) > 1e-10 ? normalize(v) : fallback;
}

vec3 mappedNormal(vec3 n)
{
    // Models without a tangent stream can reconstruct it from positions and UVs.
    vec3 dx = -dFdx(toEye), dy = -dFdy(toEye);
    vec2 du = dFdx(bumpMaskUV.xy), dv = dFdy(bumpMaskUV.xy);
    float orientation = sign(du.x * dv.y - du.y * dv.x);
    vec3 N = unit(worldNormal, unit(cross(dy, dx), vec3(0, 0, 1)));
    vec3 S = unit(worldS, (dx * dv.y - dy * du.y) * orientation);
    vec3 T = unit(worldT, (dy * du.x - dx * dv.x) * orientation);
    S = unit(S - dot(S, N) * N, vec3(0));
    vec3 B = cross(N, S);
    if (dot(B, T) < 0.0) B = -B;
    return unit(mat3(S, B, N) * n, N);
}

struct Source
{
    vec4 originRange, colorAttenuation, directionCone, params;
};
layout(binding = 11) uniform sampler2D shadowDepth;
layout(std430, binding = 12) readonly buffer ShadowData
{
    vec4 control;
    Source sources[4];
    mat4 projection[24];
} maps;

float shadowVisibility(int index, vec3 world, vec3 N, vec3 L)
{
    if (maps.control.y == 0.0) return 1.0;
    Source source = maps.sources[index];
    float tile = maps.control.w;
    float slope = 1.0 - clamp(dot(N, L), 0.0, 1.0);
    float distanceToLight = length(world - source.originRange.xyz);
    float texel = 2.0 * distanceToLight / tile;
    if (source.params.w > 0.0)
    {
        mat4 spot = maps.projection[index * 6];
        texel /= length(vec3(spot[0].x, spot[1].x, spot[2].x));
    }
    // Choose the face AFTER applying the receiver offset. Otherwise, a point
    // near the cube edge may move into its neighbor and leak a line of light.
    vec3 receiver = world + N * texel * (0.25 + 1.25 * slope) + L * texel * 0.15;
    int face = 0;
    if (source.params.w == 0.0)
    {
        vec3 ray = receiver - source.originRange.xyz;
        vec3 a = abs(ray);
        int axis = a.x >= max(a.y, a.z) ? 0 : (a.y >= a.z ? 1 : 2);
        face = axis * 2 + int(ray[axis] < 0.0);
    }
    mat4 vp = maps.projection[index * 6 + face];
    vec4 clip = vp * vec4(receiver, 1);
    if (clip.w <= 0.0) return 1.0;
    vec3 p = clip.xyz / clip.w;
    if (p.z < 0.0 || p.z > 1.0 || (source.params.w > 0.0 && any(greaterThan(abs(p.xy), vec2(1.0))))) return 1.0;
    vec2 center = (p.xy * vec2(0.5, -0.5) + 0.5) * tile;
    ivec2 origin = ivec2(face, index) * int(tile);
    if (maps.control.y == 1.0 || maps.control.z <= 0)
        return step(p.z, texelFetch(shadowDepth, origin + clamp(ivec2(center), ivec2(0), ivec2(tile - 1)), 0).r);

    // Tent-weighted percentage closer filtering. Correct each tap for the
    // receiving plane to avoid dark stripes at shallow angles. Clamp to tile.
    vec3 right = vec3(vp[0].x, vp[1].x, vp[2].x);
    vec3 up = vec3(vp[0].y, vp[1].y, vp[2].y);
    float nearTerm = min(0.5, source.originRange.w * 0.05);
    vec2 gradient = vec2(dot(N, right), -dot(N, up)) * (2.0 * nearTerm /
        (tile * dot(right, right) * max(0.05, dot(N, L)) * distanceToLight));
    float sum = 0.0;
    for (int y = -2; y <= 2; ++y)
    for (int x = -2; x <= 2; ++x)
    {
        vec2 tap = clamp(floor(center + vec2(x,y) * (maps.control.z * 0.5)), vec2(0), vec2(tile - 1));
        float depth = texelFetch(shadowDepth, origin + ivec2(tap), 0).r;
        sum += float((3 - abs(x)) * (3 - abs(y))) * step(p.z + dot(gradient, tap + 0.5 - center), depth);
    }
    return sum / 81.0;
}

vec3 worldLight(vec3 world, vec3 N, vec3 geometric)
{
    vec3 sum = vec3(0);
    for (int i = 0; i < int(maps.control.x); ++i)
    {
        Source s = maps.sources[i];
        if (s.params.y == 0.0) continue;
        vec3 L = s.originRange.xyz - world;
        float d = length(L);
        if (d >= s.originRange.w || d < 1e-4) continue;
        L /= d;
        float n = max(0.0, dot(N, L));
        if (n <= 0.0) continue;
        float falloff = s.colorAttenuation.w * (s.originRange.w * s.originRange.w / (d * d) - 1.0);
        if (s.directionCone.w > -1.0)
        {
            float cosine = dot(-L, s.directionCone.xyz);
            if (cosine <= s.directionCone.w) continue;
            falloff *= smoothstep(s.directionCone.w, max(s.directionCone.w + 1e-5, s.params.x), cosine);
        }
        vec3 direct = s.colorAttenuation.rgb * min(2.0, falloff) * n;
        direct /= max(1.0, max(direct.r, max(direct.g, direct.b)) * 0.5);
        sum += direct * shadowVisibility(i, world, geometric, L);
    }
    return sum;
}

vec3 studioLight(vec3 N, vec3 geometric)
{
    uint id = lightSet - 1u;
    vec3 n2 = N * N;
    vec3 sum = sets[id].ambient[N.x < 0 ? 1 : 0].rgb * n2.x
             + sets[id].ambient[N.y < 0 ? 3 : 2].rgb * n2.y
             + sets[id].ambient[N.z < 0 ? 5 : 4].rgb * n2.z;
    if ((flags.y & 8u) != 0u)
        sum += pow(vec3(uv.zw, stepAndBlend.x) * lighting.x, vec3(2.2));
    // The diffuse pass reuses the reflection tint varying for the eye position.
    vec3 world = envTint.xyz - toEye;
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
            if (l.originRange.w > 0 && d > l.originRange.w) continue;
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
        vec3 direct = l.colorType.rgb * (max(dot(L, N), 0.0) * scale);
        // StudioRender chooses and reorders a local light set per model.
        // Match by world position and type, never by its transient slot.
        if (type != 2 && scale > 0.0)
        for (int j = 0; j < int(maps.control.x); ++j)
        {
            Source s = maps.sources[j];
            if (s.params.z == 0.0 || (type == 3) != (s.directionCone.w > -1.0)) continue;
            if (distance(s.originRange.xyz, l.originRange.xyz) > 0.01) continue;
            float peak = max(direct.r, max(direct.g, direct.b));
            direct *= shadowVisibility(j, world, geometric, L) / max(1.0, peak / pow(lighting.x, 2.2));
            break;
        }
        sum += direct;
    }
    // Source bounds the incoming light before modulating albedo. Normalize
    // all channels together so a bright flashlight retains the material hue.
    vec3 gamma = pow(max(sum, vec3(0)), vec3(1.0 / 2.2));
    return gamma / max(lighting.x, max(gamma.r, max(gamma.g, gamma.b)));
}

vec3 detailFactor()
{
    vec3 sampleColor = texture(detailTexture, uv.xy * detail.x).rgb;
    return mix(vec3(1), sampleColor * detail.z, detail.y);
}

// Mask/detail slots hold the mirrored scene and the underwater view on this pass.
vec3 waterColor(vec4 reflection, vec4 refraction, vec4 fog, vec4 viewport)
{
    vec4 wave = flags.x != 0u ? texture(normalTexture, bumpMaskUV.xy) : vec4(0.5, 0.5, 1, 0);
    vec3 n = unit(wave.xyz * 2.0 - 1.0, vec3(0, 0, 1));
    vec3 N = mappedNormal(n);
    vec3 V = unit(toEye, N);
    vec2 screen = (gl_FragCoord.xy - viewport.xy) / viewport.zw;
    vec2 distortion = n.xy * wave.a;
    // The camera can also be underwater with fog_enable_water_fog disabled.
    if (toEye.z < 0.0)
    {
        // Looking up from below. The refraction view now contains the sky.
        if ((flags.z & 2u) == 0u) return fog.rgb;
        return texture(detailTexture, screen + distortion * refraction.a).rgb * refraction.rgb;
    }
    vec3 reflected = fog.rgb;
    if ((flags.z & 1u) != 0u)
        reflected = texture(reflectionMask, vec2(screen.x, 1.0 - screen.y) + distortion * reflection.a).rgb;
    else if ((flags.z & 4u) != 0u)
        reflected = texture(environment, reflect(-V, N)).rgb;
    vec3 transmitted = fog.rgb;
    if ((flags.z & 2u) != 0u)
    {
        // Invert the Source perspective depth mapping. Reject distorted taps
        // that cross the shoreline or sample the clear region outside the water.
        float z = texture(floorDepth, screen).r;
        float surfaceZ = 1.0 / gl_FragCoord.w;
        float bottomZ = -projectionZW.y / max(-z - projectionZW.x, 1e-7);
        float thickness = max(0.0, bottomZ - surfaceZ);
        vec2 tap = screen + distortion * refraction.a * smoothstep(0.0, 60.0, thickness);
        float displacedZ = texture(floorDepth, tap).r;
        if (displacedZ >= 1.0 || displacedZ < gl_FragCoord.z) tap = screen;
        vec3 scene = texture(detailTexture, tap).rgb;
        float visibility = z >= 1.0 ? 0.0 : exp(-thickness / clamp(fog.a, 64.0, 320.0));
        transmitted = mix(fog.rgb, scene * refraction.rgb, visibility);
    }
    float fresnel = 0.02 + 0.98 * pow(1.0 - clamp(abs(dot(V, N)), 0.0, 1.0), 5.0);
    return mix(transmitted, reflected * reflection.rgb, fresnel);
}

vec3 underwater(vec2 p)
{
    float t = detail.z;
    vec2 wave = vec2(sin(p.y * 24.0 + t * 1.9) + cos(p.x * 17.0 - t),
                     cos(p.x * 21.0 + t * 1.5) + sin(p.y * 13.0 - t * 1.2));
    vec2 tap = p + wave * vec2(0.0018, 0.0025);
    float z = texture(floorDepth, tap).r;
    float distanceZ = -projectionZW.y / max(-z - projectionZW.x, 1e-7);
    float depth = clamp((distanceZ - selfTint.a) / (detail.w - selfTint.a), 0.0, 1.0);
    if (z >= 1.0) depth = 1.0;
    vec2 r = (0.5 + depth * 1.5) / detail.xy;
    vec3 scene = texture(detailTexture, tap).rgb * 0.5;
    scene += 0.125 * (texture(detailTexture, tap + r).rgb + texture(detailTexture, tap - r).rgb
                    + texture(detailTexture, tap + vec2(r.x, -r.y)).rgb
                    + texture(detailTexture, tap - vec2(r.x, -r.y)).rgb);
    // Red attenuates faster than blue-green as the optical path grows.
    vec3 transmission = exp(-vec3(2.2, 1.2, 1.0) * depth) * (1.0 - depth * depth);
    return mix(selfTint.rgb, scene, transmission);
}

void main()
{
    if (flags.w == 6u)
    {
        outputColor = vec4(underwater(uv.xy), 1);
        return;
    }
    if (clipHeight < 0.0) discard;
    if (flags.w == 5u)
    {
        if (texture(baseTexture, uv.xy).a < 0.5) discard;
        outputColor = vec4(0, 0, 0, 1);
        return;
    }
    if (flags.w == 4u || flags.w == 7u)
    {
        if (flags.z != 0u) discard;
        vec2 coord = uv.xy;
        if (flags.w == 7u)
        {
            if (any(lessThan(uv.xyz, vec3(0))) || any(greaterThan(coord, vec2(1))) ||
                uv.z > envControl.x + envControl.y) discard;
            coord = detail.xy + coord * detail.zw;
        }
        vec2 d = 1.0 / vec2(textureSize(baseTexture, 0));
        float a = texture(baseTexture, coord).a;
        a += texture(baseTexture, coord + d).a + texture(baseTexture, coord - d).a;
        d.x = -d.x;
        a += texture(baseTexture, coord + d).a + texture(baseTexture, coord - d).a;
        float coverage = clamp(0.2 * a - stepAndBlend.y, 0.0, 1.0);
        outputColor = vec4(0.5 * mix(vec3(1), color.rgb, coverage), 1);
        return;
    }
    if (flags.w == 3u)
    {
        outputColor = vec4(waterColor(envTint, envControl, selfTint, detail), 1.0);
        return;
    }
    vec4 base = texture(baseTexture, uv.xy);
    if (flags.z != 0u) base = mix(base, texture(secondBase, uv.xy), stepAndBlend.y);
    bool alphaMask = (flags.y & 1u) != 0u || selfTint.a > 0.0;
    float alpha = color.a * (alphaMask ? 1.0 : base.a);
    if (alpha < lighting.y) discard;

    if (flags.w == 1u)
    {
        // SRC * DST + DST * SRC applies detail without overwriting destination alpha.
        outputColor = vec4(detailFactor() * 0.5, 1.0);
        return;
    }

    vec4 bump = vec4(0.5, 0.5, 1.0, 1.0);
    if (flags.x != 0u) bump = texture(normalTexture, bumpMaskUV.xy);
    vec3 normal = unit(flags.x == 2u ? bumpBasis * bump.rgb : 2.0 * bump.rgb - 1.0, vec3(0, 0, 1));

    if (flags.w == 2u)
    {
        vec3 N = mappedNormal(normal);
        vec3 V = unit(toEye, N);
        vec3 mask = texture(reflectionMask, bumpMaskUV.zw).rgb;
        if ((flags.y & 1u) != 0u) mask *= 1.0 - base.a;
        if ((flags.y & 2u) != 0u) mask *= bump.a;
        vec3 reflected = texture(environment, reflect(-V, N)).rgb * mask * envTint.rgb;
        reflected = mix(reflected, reflected * reflected, envControl.x);
        reflected = mix(vec3(dot(reflected, vec3(1.0 / 3.0))), reflected, envControl.y);
        float edge = pow(1.0 - clamp(dot(N, V), 0.0, 1.0), 5.0);
        float opacity = (flags.y & 4u) != 0u ? alpha : 1.0;
        outputColor = vec4(reflected * mix(envTint.a, 1.0, edge), opacity);
        return;
    }

    if (envControl.w > 0.0)
    {
        outputColor = vec4(0.5 * normal + 0.5, 1.0);
        return;
    }
    vec2 delta = vec2(stepAndBlend.x, 0.0);
    vec3 light;
    vec3 geometric = unit(worldNormal, unit(cross(dFdy(toEye), dFdx(toEye)), vec3(0,0,1)));
    if (lightSet != 0u)
        light = studioLight(mappedNormal(normal), geometric);
    else if (flags.x != 0u && delta.x > 0.0 && textureSize(lightmap, 0).x > 1)
    {
        vec3 weight = flags.x == 2u ? bump.rgb : max(normal * bumpBasis, vec3(0));
        light = texture(lightmap, uv.zw + delta).rgb * weight.x
              + texture(lightmap, uv.zw + 2.0 * delta).rgb * weight.y
              + texture(lightmap, uv.zw + 3.0 * delta).rgb * weight.z;
    }
    else light = texture(lightmap, uv.zw).rgb;
    if ((flags.y & 16u) != 0u)
    {
        vec3 direct = worldLight(envTint.xyz - toEye, mappedNormal(normal), geometric);
        light = pow(pow(max(light * lighting.x, vec3(0)), vec3(2.2)) + direct, vec3(1.0 / 2.2)) / lighting.x;
    }
    vec3 albedo = base.rgb * color.rgb;
    if (detail.w > 0.0) albedo *= detailFactor();
    if (envControl.z > 0.0) albedo = vec3(0);
    outputColor = vec4(albedo * mix(light * lighting.x, selfTint.rgb, selfTint.a * base.a), alpha);
}
