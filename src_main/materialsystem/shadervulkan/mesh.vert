#version 450
layout(location = 0) in vec3 position;
layout(location = 1) in vec4 vertexColor;
layout(location = 0) out vec4 color;

void main()
{
    // Source clip space has Y up. Vulkan's positive-height viewport has Y down.
    gl_Position = vec4(position.x, -position.y, position.z, 1.0);
    gl_PointSize = 1.0;
    color = vertexColor;
}
