#version 450
layout(location = 0) in vec3 position;
layout(location = 1) in vec4 vertexColor;
layout(location = 0) out vec4 color;
layout(location = 1) out vec3 surfacePosition;
layout(location = 2) flat out vec4 tint;

layout(push_constant) uniform Transform
{
    mat4 mvp;
    vec4 surfaceTint;
};

void main()
{
    gl_Position = mvp * vec4(position, 1.0);
    // Source and Vulkan both use [0,1] depth. Flip only the viewport Y axis.
    gl_Position.y = -gl_Position.y;
    gl_PointSize = 1.0;
    surfacePosition = position;
    color = vertexColor;
    tint = surfaceTint;
}
