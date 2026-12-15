#version 330 core

noperspective in vec3 localPx;
flat in vec4 color;
flat in float radiusPx;
flat in float featherPx;
flat in float periodPx;
flat in uint patternLayer;

uniform sampler1DArray patterns;
out vec4 outColor;

void main() {
    // Samples are generated at i/N, while texture coordinates address texel centers.
    float u = localPx.z / periodPx + 0.5 / float(textureSize(patterns, 0).x);
    float gapPx = texture(patterns, vec2(u, float(patternLayer))).r * periodPx;
    float distancePx = length(vec2(abs(localPx.x) + gapPx, localPx.y));

    float coverage = 1.0;
    if (featherPx > 0.0) {
        coverage = 1.0 - smoothstep(radiusPx - featherPx, radiusPx + featherPx, distancePx);
    } else if (distancePx > radiusPx) {
        discard;
    }
    if (coverage <= 0.0) {
        discard;
    }
    outColor = vec4(color.rgb, color.a * coverage);
}
