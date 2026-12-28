#version 450
layout(location = 0) in vec3 position;
layout(location = 1) in vec4 vertexColor;
layout(location = 2) in vec2 baseUV;
layout(location = 3) in vec2 lightUV;
layout(location = 4) in vec3 normal;
layout(location = 5) in vec3 tangent;
layout(location = 6) in vec3 bitangent;
layout(location = 7) in float lightStep;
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

struct Surface
{
    mat4 model;
    vec4 eye;
    vec4 bumpS, bumpT, maskS, maskT;
    vec4 envTint, envControl, selfTint, detail;
    uvec4 flags;
};
layout(std430, binding = 7) readonly buffer Surfaces { Surface surfaces[]; };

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
    gl_Position = mvp * vec4(position, 1.0);
    // Source and Vulkan both use [0,1] depth. Flip only the viewport Y axis.
    gl_Position.y = -gl_Position.y;
    gl_PointSize = 1.0;
    vec4 coord = vec4(baseUV, 0.0, 1.0);
    uv = vec4(dot(transformS, coord), dot(transformT, coord), lightUV);
    color = tint * mix(vec4(1.0), vertexColor, params.zzzw);
    lighting = params.xy;
    Surface s = surfaces[gl_InstanceIndex];
    bumpMaskUV = vec4(dot(s.bumpS, coord), dot(s.bumpT, coord), dot(s.maskS, coord), dot(s.maskT, coord));
    toEye = s.eye.xyz - (s.model * vec4(position, 1.0)).xyz;
    mat3 basis = mat3(s.model);
    worldNormal = transpose(inverse(basis)) * normal;
    worldS = basis * tangent;
    worldT = basis * bitangent;
    stepAndBlend = vec2(lightStep, vertexColor.a);
    envTint = s.envTint;
    envControl = s.envControl;
    selfTint = s.selfTint;
    detail = s.detail;
    flags = s.flags;
}
