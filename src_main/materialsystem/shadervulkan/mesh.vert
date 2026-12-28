#version 450
layout(location = 0) in vec3 position;
layout(location = 1) in vec4 vertexColor;
layout(location = 2) in vec2 baseUV;
layout(location = 3) in vec2 lightUV;
layout(location = 4) in vec3 normal;
layout(location = 5) in vec3 tangent;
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

struct Surface
{
    mat4 model;
    vec4 eye;
    vec4 bumpS, bumpT, maskS, maskT;
    vec4 envTint, envControl, selfTint, detail;
    uvec4 flags, skin;
    vec4 clip, reflectTint, refractTint, waterFog, viewport;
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
    if (s.flags.w == 6u)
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
        // Source stores two explicit weights. The last influence is implicit.
        uvec3 ids = s.skin.x + min(boneIds.xyz, uvec3(52));
        vec2 w = s.skin.y == 1u ? vec2(1, 0) : clamp(weights, 0.0, 1.0);
        if (s.skin.y == 2u) w.y = 1.0 - w.x;
        model = bones[ids.x] * w.x + bones[ids.y] * w.y
              + bones[ids.z] * max(0.0, 1.0 - w.x - w.y);
    }
    vec4 world = model * vec4(position, 1.0);
    gl_Position = mvp * (s.skin.y != 0u || params.x < 0.0 ? world : vec4(position, 1.0));
    projectionZW = s.clip.zw;
    clipHeight = (world.z - s.clip.x) * s.clip.y;
    // Source and Vulkan both use [0,1] depth. Flip only the viewport Y axis.
    gl_Position.y = -gl_Position.y;
    gl_PointSize = 1.0;
    vec4 coord = vec4(baseUV, 0.0, 1.0);
    uv = vec4(dot(transformS, coord), dot(transformT, coord), lightUV);
    color = tint * mix(vec4(1.0), vertexColor, params.zzzw);
    lighting = params.xy;
    if (params.x < 0.0) return;
    bumpMaskUV = vec4(dot(s.bumpS, coord), dot(s.bumpT, coord), dot(s.maskS, coord), dot(s.maskT, coord));
    toEye = s.eye.xyz - world.xyz;
    mat3 basis = mat3(model);
    worldNormal = transpose(inverse(basis)) * normal;
    worldS = basis * tangent;
    worldT = basis * bitangent;
    stepAndBlend = vec2(lightStep, vertexColor.a);
    envTint = s.envTint;
    if ((lightSet != 0u || (s.flags.y & 16u) != 0u) && s.flags.w == 0u) envTint.xyz = s.eye.xyz;
    envControl = s.envControl;
    selfTint = s.selfTint;
    detail = s.detail;
    flags = s.flags;
    if ((flags.y & 8u) != 0u)
    {
        uv.zw = vertexColor.rg;
        stepAndBlend.x = vertexColor.b;
    }
    if (flags.w == 4u || flags.w == 7u || (flags.y & 32u) != 0u)
        gl_Position.z = max(0.0, gl_Position.z - 0.000002 * gl_Position.w);
    if (flags.w == 7u)
    {
        uv.xyz = vec3(dot(transformS, world), dot(transformT, world), dot(s.maskS, world));
        stepAndBlend.y = clamp((uv.z - envControl.x) / max(envControl.y, 0.001), 0.0, 1.0) * envControl.z;
    }
    if (flags.w == 3u)
    {
        // Water uses the same interpolator budget as the other passes.
        flags.z = s.skin.z;
        envTint = s.reflectTint;
        envControl = s.refractTint;
        selfTint = s.waterFog;
        detail = s.viewport;
    }
}
