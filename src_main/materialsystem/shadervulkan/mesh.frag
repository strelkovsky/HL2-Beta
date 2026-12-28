#version 450
#extension GL_GOOGLE_include_directive : require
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
layout(location = 17) in vec4 fog;
layout(location = 18) in vec3 vertexLight;
layout(location = 19) in vec2 base2UV;
layout(location = 20) in vec3 vertexLight2;
layout(location = 21) in vec3 vertexLight3;
layout(location = 0) out vec4 outputColor;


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

#define FRAGMENT_LIGHTING
#include "studio.glsl"

vec3 detailFactor()
{
    vec3 sampleColor = texture(detailTexture, uv.xy * detail.x).rgb;
    return mix(vec3(1), sampleColor * detail.z, detail.y);
}

// WVTDetailCombine.fxc.h separates albedo modulation from emissive detail
// and per-direction visibility. Modes 5, 6 and 10 run during lighting.
vec4 transitionAlbedo(vec4 base, vec4 layer, int mode)
{
    float f = detail.y;
    if (mode == 0) base.rgb *= mix(vec3(1), 2.0 * layer.rgb, f);
    if (mode == 1) base.rgb += layer.rgb * f;
    if (mode == 2) base.rgb = mix(base.rgb, layer.rgb, f * layer.a);
    if (mode == 3) base = mix(base, layer, f);
    if (mode == 4) base = vec4(mix(base.rgb, layer.rgb, f * (1.0 - base.a)), layer.a);
    if (mode == 7) base.rgb *= mix(1.0, 2.0 * mix(layer.r, layer.a, base.a), f);
    if (mode == 8) base *= mix(vec4(1), layer, f);
    if (mode == 9) base.a *= mix(1.0, layer.a, f);
    if (mode == 11) base.rgb *= dot(layer.rgb, vec3(2.0 / 3.0));
    return base;
}

// Mask/detail slots hold the mirrored scene and the underwater view on this pass.
// The depth attachment belongs to the refraction camera. Above water it
// shares our projection, so its view-space Z gives the length behind the
// surface along the view axis. Never fetch across foreground silhouettes.
vec2 waterRefractionUV(vec2 screen, vec2 offset)
{
    float z = texture(floorDepth, screen).r;
    float bottom = -projectionZW.y / max(-z - projectionZW.x, 1e-7);
    float path = max(0.0, bottom - 1.0 / gl_FragCoord.w);
    vec2 tap = screen + offset * smoothstep(0.0, 48.0, path);
    float shifted = texture(floorDepth, tap).r;
    return shifted < gl_FragCoord.z || (shifted >= 1.0 && z < 1.0) ? screen : tap;
}

// A grazing ray covers a long strip of the surface. Band-limit the normal
// before using it as a UV displacement, not just the final reflected color.
vec4 waterNormal(vec2 p)
{
    vec2 texels = p * vec2(textureSize(normalTexture, 0));
    vec2 dx = dFdx(texels), dy = dFdy(texels);
    float footprint = max(dot(dx, dx), dot(dy, dy));
    return textureLod(normalTexture, p, 0.5 * log2(max(footprint, 1.0)));
}

vec3 waterReflection(vec2 p)
{
    // Approximate the distorted pixel footprint with four bilinear taps.
    vec2 texel = 1.0 / vec2(textureSize(reflectionMask, 0));
    vec2 radius = clamp(0.25 * fwidth(p), 0.45 * texel, 2.0 * texel);
    vec2 other = vec2(radius.x, -radius.y);
    return 0.25 * (texture(reflectionMask, p + radius).rgb + texture(reflectionMask, p - radius).rgb
                 + texture(reflectionMask, p + other).rgb + texture(reflectionMask, p - other).rgb);
}

vec3 waterColor(vec4 reflection, vec4 refraction, vec4 fog)
{
    bool enhanced = (flags.z & 16u) != 0u;
    vec4 wave = vec4(0.5, 0.5, 1, 0);
    if (flags.x != 0u)
        wave = enhanced ? waterNormal(bumpMaskUV.xy) : texture(normalTexture, bumpMaskUV.xy);
    vec3 n = wave.xyz * 2.0 - 1.0;
    if (enhanced && flags.x != 0u)
    {
        // Cross the animated VTF with a finer wave train. Rotate slopes
        // back into the original tangent frame before combining them.
        mat2 rotation = mat2(0.8, 0.6, -0.6, 0.8);
        vec2 fineUV = rotation * bumpMaskUV.xy * 3.7;
        vec2 slope = waterNormal(fineUV).xy * 2.0 - 1.0;
        float nearWeight = 1.0 - smoothstep(320.0, 1600.0, length(toEye));
        n.xy += (slope * rotation) * (0.32 * nearWeight);
        n = unit(n, vec3(0, 0, 1));
    }
    vec3 N = mappedNormal(n);
    vec3 V = unit(toEye, N);
    vec3 projected = uv.xyz / uv.w;
    vec2 screen = projected.xy;
    vec2 distortion = n.xy * wave.a;
    if (enhanced)
    {
        // Ease the displacement to zero before a clamped lookup can stretch
        // the border of either projected view into a long streak.
        vec2 border = min(screen, 1.0 - screen);
        distortion *= smoothstep(vec2(0.0), vec2(0.045), border);
    }
    // The camera can also be underwater with fog_enable_water_fog disabled.
    if (toEye.z < 0.0)
    {
        // Looking up from below. The refraction view now contains the sky.
        if ((flags.z & 2u) == 0u) return fog.rgb;
        return texture(detailTexture, screen + distortion * refraction.a).rgb * refraction.rgb;
    }
    vec3 reflected = fog.rgb;
    if ((flags.z & 1u) != 0u)
    {
        vec2 tap = projected.xz + distortion * reflection.a;
        reflected = enhanced ? waterReflection(tap) : texture(reflectionMask, tap).rgb;
    }
    else if ((flags.z & 12u) == 12u)
        reflected = texture(environment, reflect(-V, N)).rgb;
    vec3 transmitted = fog.rgb;
    if ((flags.z & 8u) == 0u)
    {
        // Water_ps20 blends only the two projected views. An environment
        // map is a separate WaterCheap pass, faded in by world distance.
        vec3 scene = reflected * reflection.rgb;
        if ((flags.z & 2u) != 0u)
        {
            vec2 offset = distortion * refraction.a;
            vec2 tap = enhanced ? waterRefractionUV(screen, offset) : screen + offset;
            transmitted = texture(detailTexture, tap).rgb * refraction.rgb;
            vec3 tangentEye = toEye * mat3(worldS, worldT, worldNormal);
            float cosine = dot(unit(tangentEye, V), n);
            float factor = pow(1.0 - clamp(cosine, 0.0, 1.0), 5.0);
            // Schlick reflectance for air to water, index of refraction 1.333.
            if (enhanced) factor = 0.0204 + 0.9796 * factor;
            scene = (flags.z & 1u) != 0u ? mix(transmitted, scene, factor) : transmitted;
        }
        if ((flags.z & 4u) == 0u) return scene;
        vec3 bump = flags.x != 0u ? texture(normalTexture, bumpMaskUV.zw).xyz * 2.0 - 1.0 : n;
        vec3 normal = mat3(worldS, worldT, worldNormal) * bump;
        float fresnel = pow(1.0 - clamp(dot(V, normal), 0.0, 1.0), 5.0);
        vec3 cheap = fog.rgb + texture(environment, reflect(-V, unit(normal, N))).rgb * fresnel;
        float alpha = (flags.z & 3u) == 0u ? 1.0 :
            clamp((length(toEye) - detail.x) / max(detail.y - detail.x, 0.001), 0.0, 1.0);
        return mix(scene, min(cheap, vec3(1)), alpha);
    }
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

vec3 encodeSRGB(vec3 value)
{
    value = max(value, vec3(0));
    return mix(1.055 * pow(value, vec3(1.0 / 2.4)) - 0.055, value * 12.92, lessThanEqual(value, vec3(0.0031308)));
}

// Refract_ps20.fxc uses the same scrolling coordinates for the normal and
// tint maps. The source is the framebuffer as it was before this group drew.
vec4 refractColor()
{
    vec4 wave = flags.x != 0u ? texture(normalTexture, bumpMaskUV.xy) : vec4(0.5, 0.5, 1, 1);
    vec3 n = wave.xyz * 2.0 - 1.0;
    vec2 screen = uv.xy / uv.w;
    vec2 tap = screen + n.xy * (wave.a * selfTint.a);
    vec3 tint = selfTint.rgb;
    if ((flags.z & 1u) != 0u) tint *= 2.0 * texture(reflectionMask, bumpMaskUV.xy).rgb;
    vec3 result;
    if ((flags.z & 2u) != 0u)
    {
        // The original four bilinear taps approximate a 3x3 box at 512x512.
        vec2 d = vec2(-0.5, 1.0) / 512.0;
        result = (4.0 * texture(baseTexture, tap + d.xx).rgb
                + 2.0 * texture(baseTexture, tap + d.yx).rgb
                + 2.0 * texture(baseTexture, tap + d.xy).rgb
                + texture(baseTexture, tap + d.yy).rgb) / 9.0;
    }
    else result = texture(baseTexture, tap).rgb;
    result *= tint;
    if ((flags.z & 4u) != 0u)
        result = mix(texture(baseTexture, screen).rgb, result, -uv.z * uv.z * uv.z);
    if ((flags.z & 8u) != 0u)
    {
        mat3 basis = mat3(worldS, worldT, worldNormal);
        vec3 N = unit(n * basis, vec3(0, 0, 1));
        vec3 spec = texture(environment, reflect(-toEye, N)).rgb * wave.a * envTint.rgb;
        spec = mix(spec, spec * spec, envControl.x);
        result += mix(vec3(dot(spec, vec3(1.0 / 3.0))), spec, envControl.y);
    }
    return vec4(result, wave.a);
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

#include "post.glsl"

void shade()
{
    if (flags.w == 9u)
    {
        outputColor = ambientOcclusion();
        return;
    }
    if (flags.w == 11u)
    {
        outputColor = vec4(extractHighlights(), 1.0);
        return;
    }
    if (flags.w == 12u || flags.w == 13u)
    {
        outputColor = vec4(blurHighlights(uv.xy, flags.w == 12u), 1.0);
        return;
    }
    if (flags.w == 10u)
    {
        vec3 scene = flags.x != 0u ? fxaa(uv.xy) : texelFetch(detailTexture, ivec2(gl_FragCoord.xy), 0).rgb;
        if (selfTint.x > 0.0) scene *= resolveOcclusion();
        if (selfTint.y > 0.0)
        {
            vec2 size = vec2(textureSize(secondBase, 0));
            vec3 glow = textureLod(secondBase, gl_FragCoord.xy / (4.0 * size), 0.0).rgb;
            scene += (1.0 - scene) * glow * (0.32 * selfTint.y);
        }
        outputColor = vec4(scene, 1.0);
        return;
    }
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
    if (flags.w == 8u)
    {
        outputColor = refractColor();
        return;
    }
    if (flags.w == 3u)
    {
        outputColor = vec4(waterColor(envTint, envControl, selfTint), 1.0);
        return;
    }
    vec4 base = texture(baseTexture, uv.xy);
    if (flags.z == 3u)
        base *= texture(secondBase, base2UV);
    else if (flags.z != 0u)
    {
        float weight = flags.z == 2u ? 1.0 - texture(lightmap, uv.zw).a : stepAndBlend.y;
        base = mix(base, texture(secondBase, base2UV), weight);
    }
    int mode = int(detail.w) - 2;
    vec4 layer = vec4(1);
    if (mode >= 0)
    {
        layer = texture(detailTexture, uv.xy * detail.x);
        base = transitionAlbedo(base, layer, mode);
    }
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
    bool secondNormal = (flags.y & 256u) != 0u;
    if (secondNormal)
        bump.rgb = mix(bump.rgb, texture(reflectionMask, bumpMaskUV.zw).rgb, stepAndBlend.y);
    vec3 normal = unit(flags.x == 2u ? bumpBasis * bump.rgb : 2.0 * bump.rgb - 1.0, vec3(0, 0, 1));

    if (flags.w == 2u)
    {
        vec3 N = mappedNormal(normal);
        // VertexLitGeneric passes tangentSpaceTranspose as three rows and
        // multiplies the sampled normal as a row vector for the cube lookup.
        if (lightSet != 0u)
            N = unit(normal * mat3(worldS, worldT, worldNormal), N);
        vec3 V = unit(toEye, N);
        vec3 mask = secondNormal ? vec3(1) : texture(reflectionMask, bumpMaskUV.zw).rgb;
        if ((flags.y & 1u) != 0u) mask *= 1.0 - base.a;
        if ((flags.y & 2u) != 0u) mask *= bump.a;
        vec3 reflected = texture(environment, reflect(-V, N)).rgb * mask * envTint.rgb;
        reflected = mix(reflected, reflected * reflected, envControl.x);
        vec3 grey = (flags.y & 512u) != 0u ? vec3(0.299, 0.587, 0.114) : vec3(1.0 / 3.0);
        reflected = mix(vec3(dot(reflected, grey)), reflected, envControl.y);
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
    if ((flags.y & 64u) != 0u)
    {
        light = vertexLight;
        if (flags.x != 0u)
        {
            vec3 weight = flags.x == 2u ? bump.rgb : clamp((2.0 * bump.rgb - 1.0) * bumpBasis, 0.0, 1.0);
            light = mat3(vertexLight, vertexLight2, vertexLight3) * weight;
        }
    }
    else if (lightSet != 0u)
    {
        vec3 baked = (flags.y & 8u) != 0u ? vec3(uv.zw, stepAndBlend.x) : vec3(0);
        vec3 linear = studioLinear(lightSet - 1u, envTint.xyz - toEye, mappedNormal(normal), geometric, baked, lighting.x);
        light = studioGamma(linear, lighting.x);
    }
    else if (flags.x != 0u && delta.x > 0.0 && textureSize(lightmap, 0).x > 1)
    {
        vec3 weight = flags.x == 2u ? bump.rgb : clamp((2.0 * bump.rgb - 1.0) * bumpBasis, 0.0, 1.0);
        if (mode == 10 && flags.x == 1u) weight *= 2.0 * layer.rgb;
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
    if (detail.w == 1.0) albedo *= detailFactor();
    if (envControl.z > 0.0) albedo = vec3(0);
    outputColor = vec4(albedo * mix(light * lighting.x, selfTint.rgb, selfTint.a * base.a), alpha);
    if (mode == 5) outputColor.rgb += detail.y * layer.rgb;
    if (mode == 6)
    {
        float threshold = detail.y > 0.5 ? 1.0 - detail.y : 0.5;
        float gain = detail.y > 0.5 ? 1.0 / detail.y : 4.0 * detail.y;
        outputColor.rgb += clamp((layer.rgb - threshold) * gain, 0.0, 1.0);
    }
}

void main()
{
    shade();
    outputColor.rgb = mix(outputColor.rgb, fog.rgb, clamp(fog.a, 0.0, 1.0));
    // D3D9 applies fixed-function fog before the sRGB framebuffer write.
    if (flags.w == 8u) outputColor.rgb = encodeSRGB(outputColor.rgb);
}
