#version 330 core

noperspective in vec2 localPx;
flat in vec4 color;
flat in float radiusPx;
flat in float featherPx;

out vec4 outColor;

void main() {
    float distancePx = length(localPx);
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
