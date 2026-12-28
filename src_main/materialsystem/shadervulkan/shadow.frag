#version 450
// Only the base alpha is needed. The light depth attachment cannot be
// sampled until this pass finishes.
layout(binding = 0) uniform sampler2D baseTexture;
layout(location = 0) in vec4 color;
layout(location = 1) in vec4 uv;
layout(location = 2) flat in vec2 lighting;
void main()
{
    if (lighting.y > 0.0 && texture(baseTexture, uv.xy).a * color.a < lighting.y) discard;
}
