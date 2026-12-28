#version 450
layout(binding = 0) uniform sampler2D baseTexture;
layout(binding = 1) uniform sampler2D lightmap;
layout(location = 0) in vec4 color;
layout(location = 1) in vec4 uv;
layout(location = 2) flat in vec2 lighting;
layout(location = 0) out vec4 outputColor;

void main()
{
    vec4 albedo = texture(baseTexture, uv.xy) * color;
    vec3 light = texture(lightmap, uv.zw).rgb * lighting.x;
    if (albedo.a < lighting.y) discard;
    outputColor = vec4(albedo.rgb * light, albedo.a);
}
