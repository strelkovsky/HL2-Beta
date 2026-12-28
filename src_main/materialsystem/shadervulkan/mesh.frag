#version 450
layout(location = 0) in vec4 color;
layout(location = 1) in vec3 surfacePosition;
layout(location = 2) flat in vec4 tint;
layout(location = 0) out vec4 outputColor;

void main()
{
    outputColor = color;
    if (tint.a > 1.5)
    {
        outputColor = vec4(0.73, 0.82, 0.89, 1.0);
    }
    else if (tint.a > 0.0)
    {
        // Flat world preview until material textures and lightmaps are sampled.
        vec3 n = normalize(cross(dFdy(surfacePosition), dFdx(surfacePosition)));
        float sun = max(dot(n, normalize(vec3(-0.45, -0.65, 0.8))), 0.0);
        vec3 ambient = mix(vec3(0.31, 0.30, 0.29), vec3(0.60, 0.68, 0.78), n.z * 0.5 + 0.5);
        vec3 lit = tint.rgb * (ambient + vec3(0.66, 0.58, 0.47) * sun);
        // BSP debug vertex colors vary from face to face, even on continuous walls.
        float distanceFade = 1.0 - exp(-0.00024 / gl_FragCoord.w);
        outputColor = vec4(mix(lit, vec3(0.69, 0.77, 0.84), distanceFade), 1.0);
    }
}
