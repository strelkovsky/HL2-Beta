#version 450
layout(location = 0) in vec3 position;
layout(location = 1) in vec4 vertexColor;
layout(location = 2) in vec2 baseUV;
layout(location = 3) in vec2 lightUV;
layout(location = 0) out vec4 color;
layout(location = 1) out vec4 uv;
layout(location = 2) flat out vec2 lighting;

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
}
