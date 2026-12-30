#version 450
#extension GL_GOOGLE_include_directive : require
layout(location = 0) in vec3 position;
#ifdef SHADERAPIDX12
// IA provides RGBA8 while CMeshBuilder writes BGRA bytes.
layout(location = 1) in vec4 packedColor;
#define vertexColor packedColor.bgra
#else
layout(location = 1) in vec4 vertexColor;
#endif
layout(location = 2) in vec2 baseUV;
layout(location = 3) in vec2 lightUV;
layout(location = 4) in vec3 normal;
layout(location = 5) in vec4 tangent;
layout(location = 6) in vec3 bitangent;
layout(location = 7) in float lightStep;
layout(location = 8) in vec2 weights;
layout(location = 9) in uvec4 boneIds;
layout(location = 0) out vec4 color;
layout(location = 1) out vec4 uv;
layout(location = 2) flat out vec2 lighting;
layout(location = 3) out vec4 bumpMaskUV;
layout(location = 4) out vec3 toEye;
layout(location = 5) out vec3 worldNormal;
layout(location = 6) out vec3 worldS;
layout(location = 7) out vec3 worldT;
layout(location = 8) out vec2 stepAndBlend;
layout(location = 9) flat out vec4 envTint;
layout(location = 10) flat out vec4 envControl;
layout(location = 11) flat out vec4 selfTint;
layout(location = 12) flat out vec4 detail;
layout(location = 13) flat out uvec4 flags;
layout(location = 14) out float clipHeight;
layout(location = 15) flat out vec2 projectionZW;
layout(location = 16) flat out uint lightSet;
layout(location = 17) out vec4 fog;
layout(location = 18) out vec3 vertexLight;
layout(location = 19) out vec2 base2UV;
layout(location = 20) out vec3 vertexLight2;
layout(location = 21) out vec3 vertexLight3;

#include "studio.glsl"

struct Surface
{
    mat4 model;
    vec4 eye;
    vec4 bumpS, bumpT, maskS, maskT;
    vec4 envTint, envControl, selfTint, detail;
    uvec4 flags, skin;
    vec4 clip, reflectTint, refractTint, waterFog, viewport, raster, base2S, base2T, fogColor, fogParams;
};
layout(std430, binding = 7) readonly buffer Surfaces { Surface surfaces[]; };

layout(std430, binding = 8) readonly buffer Palettes { mat4 bones[]; };

layout(push_constant) uniform Transform
{
    mat4 mvp;
    vec4 tint;
    vec4 params;
    vec4 transformS;
    vec4 transformT;
};

void main()
{
    Surface s = surfaces[gl_InstanceIndex];
    lightSet = s.skin.w;
    fog = vec4(0);
    vertexLight = vec3(1);
    vertexLight2 = vertexLight3 = vec3(0);
    if (s.flags.w == 6u || (s.flags.w >= 9u && s.flags.w <= 13u))
    {
        // Full-screen triangle. A nonzero base vertex only rotates the corners.
        vec2 corner = vec2((gl_VertexIndex % 3) == 1 ? 2 : 0, (gl_VertexIndex % 3) == 2 ? 2 : 0);
        gl_Position = vec4(corner * 2.0 - 1.0, 0, 1);
        uv = vec4(corner, 0, 0);
        flags = s.flags;
        selfTint = s.waterFog;
        detail = s.viewport;
        projectionZW = s.clip.zw;
        clipHeight = 0;
        return;
    }
    mat4 model = s.model;
    if (s.skin.y != 0u)
    {
        // common_vs_fxc.h uses both stored weights for two-bone strips.
        // Only a third influence has an implicit weight.
        uvec3 ids = s.skin.x + min(boneIds.xyz, uvec3(52));
        model = bones[ids.x];
        if (s.skin.y >= 2u)
            model = model * weights.x + bones[ids.y] * weights.y;
        if (s.skin.y == 3u)
            model += bones[ids.z] * (1.0 - weights.x - weights.y);
    }
    vec4 world = model * vec4(position, 1.0);
    world.w = 1.0;
    gl_Position = mvp * (s.skin.y != 0u || s.flags.w == 8u || params.x < 0.0 ? world : vec4(position, 1.0));
    projectionZW = s.clip.zw;
    clipHeight = (world.z - s.clip.x) * s.clip.y;
    // Source and Vulkan both use [0,1] depth. Flip only the viewport Y axis.
    gl_Position.y = -gl_Position.y;
    gl_PointSize = 1.0;
    vec4 coord = vec4(baseUV, 0.0, 1.0);
    uv = vec4(dot(transformS, coord), dot(transformT, coord), lightUV);
    base2UV = vec2(dot(s.base2S, coord), dot(s.base2T, coord));
    color = tint * mix(vec4(1.0), vertexColor, params.zzzw);
    lighting = params.xy;
    if (params.x < 0.0) return;
    bumpMaskUV = vec4(dot(s.bumpS, coord), dot(s.bumpT, coord), dot(s.maskS, coord), dot(s.maskT, coord));
    toEye = s.eye.xyz - world.xyz;
    // RangeFog and WaterFog in common_vs_fxc.h use clip Z before division.
    vec4 f = s.fogParams;
    if (f.w > 0.0 && f.y > f.x)
    {
        float distanceInFog = gl_Position.z - f.x;
        if (f.w == 2.0)
            distanceInFog = gl_Position.z * max(0.0, f.z - world.z) / max(toEye.z, 1e-5);
        // Interpolate the unclipped coordinate across the original triangle.
        fog = vec4(s.fogColor.rgb, distanceInFog / (f.y - f.x));
    }
    mat3 basis = mat3(model);
    // SkinPositionNormalAndTangentSpace transforms N and S with the same
    // blended matrix. Reconstruct T after deformation using the studio sign.
    worldNormal = s.skin.y != 0u ? basis * normal : transpose(inverse(basis)) * normal;
    worldS = basis * tangent.xyz;
    worldT = tangent.w != 0.0 ? cross(worldNormal, worldS) * tangent.w : basis * bitangent;
    stepAndBlend = vec2(lightStep, vertexColor.a);
    envTint = s.envTint;
    if ((lightSet != 0u || (s.flags.y & 16u) != 0u) && s.flags.w == 0u) envTint.xyz = s.eye.xyz;
    envControl = s.envControl;
    selfTint = s.selfTint;
    detail = s.detail;
    flags = s.flags;
    if ((flags.y & 64u) != 0u && flags.w == 0u)
    {
        vec3 N = dot(worldNormal, worldNormal) > 1e-8 ? worldNormal : vec3(0, 0, 1);
        vec3 baked = (flags.y & 8u) != 0u ? vertexColor.rgb : vec3(0);
        uint id = lightSet - 1u;
        vec3 flatLight = studioLinear(id, world.xyz, N, N, baked, params.x);
        vertexLight = studioGamma(flatLight, params.x);
        if (flags.x != 0u)
        {
            // CalculateWorldBumpBasis and DoBumpedLighting in common_vs_fxc.h.
            // Normalize the three contributions together so a flat normal
            // reproduces the illumination of the geometric normal.
            mat3 tangentFrame = mat3(worldS, worldT, N);
            mat3 axes = transpose(bumpBasis * tangentFrame);
            vec3 a = studioLinear(id, world.xyz, axes[0], N, baked, params.x);
            vec3 b = studioLinear(id, world.xyz, axes[1], N, baked, params.x);
            vec3 c = studioLinear(id, world.xyz, axes[2], N, baked, params.x);
            vec3 average = (a + b + c) * 0.57735027;
            vec3 correction = pow(max(flatLight, vec3(0)), vec3(1.0 / 2.2))
                            / (params.x * max(average, vec3(1e-8)));
            vertexLight = a * correction;
            vertexLight2 = b * correction;
            vertexLight3 = c * correction;
        }
    }
    else if ((flags.y & 8u) != 0u)
    {
        uv.zw = vertexColor.rg;
        stepAndBlend.x = vertexColor.b;
    }
    // D3D9's constant bias is in normalized depth, Vulkan's is in depth
    // buffer units. Keep clip Z linear even for vertices behind the eye.
    float bias = flags.w == 4u || flags.w == 7u ? -0.000002 : s.raster.x;
    gl_Position.z += bias * gl_Position.w;
    if (flags.w == 7u)
    {
        uv.xyz = vec3(dot(transformS, world), dot(transformT, world), dot(s.maskS, world));
        stepAndBlend.y = clamp((uv.z - envControl.x) / max(envControl.y, 0.001), 0.0, 1.0) * envControl.z;
    }
    if (flags.w == 8u)
    {
        uv = vec4((gl_Position.xy + gl_Position.w) * 0.5,
                  (mvp * vec4(worldNormal, 0.0)).z, gl_Position.w);
        toEye = toEye * mat3(worldS, worldT, worldNormal);
        selfTint = s.refractTint;
    }
    if (flags.w == 3u)
    {
        // Water_vs20 projects both lookups before interpolation. Vulkan's
        // Y flip is already applied. Divide by the interpolated W per pixel.
        uv = vec4((gl_Position.xy + gl_Position.w) * 0.5,
                  (gl_Position.w - gl_Position.y) * 0.5, gl_Position.w);
        bumpMaskUV.zw = baseUV; // WaterCheap_vs20 uses untransformed coordinates.
        flags.z = s.skin.z;
        envTint = s.reflectTint;
        envControl = s.refractTint;
        selfTint = s.waterFog;
    }
}
