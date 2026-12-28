#version 450
layout(location = 0) out vec3 color;

const vec2 positions[3] = vec2[](vec2(0, -0.65), vec2(0.65, 0.6), vec2(-0.65, 0.6));
const vec3 colors[3] = vec3[](vec3(1, 0.45, 0.08), vec3(0.15, 0.8, 1), vec3(0.3, 0.15, 0.95));

void main()
{
    gl_Position = vec4(positions[gl_VertexIndex], 0, 1);
    color = colors[gl_VertexIndex];
}
