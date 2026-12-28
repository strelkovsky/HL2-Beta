// Screen-space passes share the source scene's color (detailTexture) and
// depth (floorDepth). detail.xy is the extent, detail.zw the projection scale.
float viewDepth(float raw)
{
    return -projectionZW.y / max(-raw - projectionZW.x, 1e-7);
}

vec3 viewPosition(ivec2 pixel)
{
    float raw = texelFetch(floorDepth, pixel, 0).r;
    // A viewmodel must not cast a halo onto nearby world geometry either.
    float z = raw <= 0.3 || raw >= 1.0 ? 4096.0 : viewDepth(raw);
    // Source's viewport has a half-pixel bias. Positive view Z points away.
    vec2 ray = (2.0 * vec2(pixel) / detail.xy - 1.0) / abs(detail.zw);
    return vec3(ray, 1.0) * z;
}

vec3 surfaceDelta(ivec2 p, ivec2 offset, vec3 center)
{
    vec3 a = viewPosition(p + offset) - center;
    vec3 b = center - viewPosition(p - offset);
    return abs(a.z) < abs(b.z) ? a : b;
}

// Store view depth to 1/16 unit in GB for edge-aware upsampling.
vec4 packOcclusion(float ao, float z)
{
    float d = min(65535.0, floor(z * 16.0 + 0.5));
    return vec4(ao, floor(d / 256.0) / 255.0, mod(d, 256.0) / 255.0, 1.0);
}

vec4 ambientOcclusion()
{
    ivec2 size = ivec2(detail.xy);
    ivec2 p = ivec2(gl_FragCoord.xy) * 2 + 1;
    if (any(greaterThanEqual(p, size - 1))) return packOcclusion(0.0, 4096.0);
    float raw = texelFetch(floorDepth, p, 0).r;
    // Ignore clear sky and the separate, compressed viewmodel depth range.
    if (raw <= 0.3 || raw >= 1.0) return packOcclusion(0.0, 4096.0);
    vec3 center = viewPosition(p);
    if (center.z > 2400.0) return packOcclusion(0.0, center.z);
    vec3 dx = surfaceDelta(p, ivec2(1, 0), center);
    vec3 dy = surfaceDelta(p, ivec2(0, 1), center);
    vec3 N = unit(cross(dy, dx), vec3(0, 0, -1));
    float angle = 6.2831853 * fract(52.982 * fract(dot(vec2(p), vec2(0.06711056, 0.00583715))));
    vec2 dir = vec2(cos(angle), sin(angle));
    const mat2 turn = mat2(-0.737369, 0.675490, -0.675490, -0.737369);
    const float radius = 36.0;
    vec2 extent = min(vec2(112.0), 0.5 * detail.xy * abs(detail.zw) * radius / center.z);
    float sum = 0.0;
    const int taps = 24;
    for (int i = 0; i < taps; ++i)
    {
        float t = (float(i) + 0.5) / float(taps);
        ivec2 q = p + ivec2(round(dir * (1.5 + extent * t * t)));
        dir = turn * dir;
        if (any(lessThan(q, ivec2(0))) || any(greaterThanEqual(q, size))) continue;
        vec3 delta = viewPosition(q) - center;
        float d2 = max(dot(delta, delta), 0.0001);
        float falloff = max(0.0, 1.0 - d2 / (radius * radius));
        float cosine = (dot(N, delta) - 0.08) * inversesqrt(d2);
        sum += max(cosine - 0.07, 0.0) * falloff;
    }
    float fade = 1.0 - smoothstep(1200.0, 2400.0, center.z);
    return packOcclusion(sum * (3.0 / float(taps)) * fade, center.z);
}

float resolveOcclusion()
{
    ivec2 p = ivec2(gl_FragCoord.xy);
    float raw = texelFetch(floorDepth, p, 0).r;
    if (raw <= 0.3 || raw >= 1.0) return 1.0;
    float z = viewDepth(raw);
    if (z > 2400.0) return 1.0;
    float scale = 1.0 / max(1.0, z * 0.012);
    ivec2 last = textureSize(reflectionMask, 0) - 1;
    float sum = 0.0, weights = 0.0;
    for (int y = -1; y <= 1; ++y)
    for (int x = -1; x <= 1; ++x)
    {
        ivec2 q = clamp(p / 2 + ivec2(x, y), ivec2(0), last);
        vec3 sampleAO = texelFetch(reflectionMask, q, 0).rgb;
        float delta = (dot(sampleAO.gb, vec2(256.0, 1.0) * (255.0 / 16.0)) - z) * scale;
        vec2 shift = vec2(2 * q + 1 - p);
        float weight = exp2(-dot(shift, shift) * 0.16 - delta * delta);
        weights += weight;
        sum += weight * sampleAO.r;
    }
    return 1.0 - min(0.42, selfTint.x * 0.65 * sum / max(weights, 0.1));
}

float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }

// The scene is display encoded. Select bright pixels before averaging so
// small lamps survive downsampling and dark textures produce zero glow.
vec3 extractHighlights()
{
    ivec2 origin = ivec2(gl_FragCoord.xy) * 4;
    vec3 sum = vec3(0);
    for (int y = 0; y < 4; ++y)
    for (int x = 0; x < 4; ++x)
    {
        ivec2 p = min(origin + ivec2(x, y), ivec2(detail.xy) - 1);
        vec3 c = texelFetch(detailTexture, p, 0).rgb;
        float brightness = mix(luma(c), max(c.r, max(c.g, c.b)), 0.35);
        sum += c * c * smoothstep(0.65, 0.98, brightness);
    }
    return sum / 16.0;
}

// Pair adjacent Gaussian taps with the linear clamp sampler.
vec3 blurHighlights(vec2 p, bool horizontal)
{
    vec2 stepUV = (horizontal ? vec2(1, 0) : vec2(0, 1)) / vec2(textureSize(secondBase, 0));
    const float offsets[6] = float[6](1.47925, 3.45171, 5.42446, 7.39766, 9.37146, 11.34600);
    const float weights[6] = float[6](0.175898, 0.133876, 0.081900, 0.040271, 0.015915, 0.005055);
    vec3 sum = textureLod(secondBase, p, 0.0).rgb * 0.094170;
    for (int i = 0; i < 6; ++i)
    {
        vec2 delta = offsets[i] * stepUV;
        sum += weights[i] * (textureLod(secondBase, p + delta, 0.0).rgb
                           + textureLod(secondBase, p - delta, 0.0).rgb);
    }
    return sum;
}

// FXAA on the display-encoded color. Preserve low contrast surfaces, search
// both directions along silhouettes and move only across the chosen edge.
float luminanceAt(vec2 p) { return luma(textureLod(detailTexture, p, 0.0).rgb); }

vec3 fxaa(vec2 p)
{
    vec2 pixel = 1.0 / detail.xy;
    vec2 dx = vec2(pixel.x, 0), dy = vec2(0, pixel.y);
    vec3 rgb = textureLod(detailTexture, p, 0.0).rgb;
    float m = luma(rgb);
    float n = luminanceAt(p - dy), s = luminanceAt(p + dy);
    float w = luminanceAt(p - dx), e = luminanceAt(p + dx);
    float low = min(m, min(min(n, s), min(w, e)));
    float high = max(m, max(max(n, s), max(w, e)));
    float contrast = high - low;
    if (contrast < max(0.035, high * 0.125)) return rgb;
    float nw = luminanceAt(p - dy - dx), ne = luminanceAt(p - dy + dx);
    float sw = luminanceAt(p + dy - dx), se = luminanceAt(p + dy + dx);
    float h = abs(nw + sw - 2.0*w) + 2.0*abs(n + s - 2.0*m) + abs(ne + se - 2.0*e);
    float v = abs(nw + ne - 2.0*n) + 2.0*abs(w + e - 2.0*m) + abs(sw + se - 2.0*s);
    bool horizontal = h >= v;
    vec2 across = horizontal ? dy : dx;
    vec2 along = horizontal ? dx : dy;
    float a = horizontal ? n : w, b = horizontal ? s : e;
    if (abs(a - m) > abs(b - m)) { across = -across; b = a; }
    float edge = 0.5 * (m + b);
    float threshold = 0.25 * abs(m - b);
    vec2 start = p + 0.5 * across;
    vec2 dist = vec2(1.0), delta = vec2(0);
    const float steps[6] = float[6](1.0, 1.5, 2.0, 2.0, 3.0, 5.0);
    for (int i = 0; i < 6; ++i)
    {
        if (abs(delta.x) < threshold) delta.x = luminanceAt(start - along * dist.x) - edge;
        if (abs(delta.y) < threshold) delta.y = luminanceAt(start + along * dist.y) - edge;
        if (abs(delta.x) >= threshold && abs(delta.y) >= threshold) break;
        if (abs(delta.x) < threshold) dist.x += steps[i];
        if (abs(delta.y) < threshold) dist.y += steps[i];
    }
    float nearest = dist.x < dist.y ? delta.x : delta.y;
    float shift = (nearest * (m - edge) < 0.0) ? 0.5 - min(dist.x, dist.y) / (dist.x + dist.y) : 0.0;
    float avg = (2.0 * (n + s + w + e) + nw + ne + sw + se) / 12.0;
    float subpixel = smoothstep(0.0, 1.0, abs(avg - m) / contrast);
    return textureLod(detailTexture, p + across * max(shift, 0.62 * subpixel * subpixel), 0.0).rgb;
}
