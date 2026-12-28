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
layout(location = 0) out vec4 outputColor;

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

void main()
{
    if (clipHeight < 0.0) discard;
    if (flags.w == 4u)
    {
        vec2 d = 1.0 / vec2(textureSize(baseTexture, 0));
        float a = texture(baseTexture, uv.xy).a;
        a += texture(baseTexture, uv.xy + d).a + texture(baseTexture, uv.xy - d).a;
        d.x = -d.x;
        a += texture(baseTexture, uv.xy + d).a + texture(baseTexture, uv.xy - d).a;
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
    if (flags.x != 0u && delta.x > 0.0 && textureSize(lightmap, 0).x > 1)
    {
        vec3 weight = flags.x == 2u ? bump.rgb : max(normal * bumpBasis, vec3(0));
        light = texture(lightmap, uv.zw + delta).rgb * weight.x
              + texture(lightmap, uv.zw + 2.0 * delta).rgb * weight.y
              + texture(lightmap, uv.zw + 3.0 * delta).rgb * weight.z;
    }
    else light = texture(lightmap, uv.zw).rgb;
    vec3 albedo = base.rgb * color.rgb;
    if (detail.w > 0.0) albedo *= detailFactor();
    if (envControl.z > 0.0) albedo = vec3(0);
    outputColor = vec4(albedo * mix(light * lighting.x, selfTint.rgb, selfTint.a * base.a), alpha);
}
