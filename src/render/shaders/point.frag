#version 330 core

noperspective in vec2 localPx;
flat in vec4 color;
flat in float radiusPx;
flat in float featherPx;

out vec4 outColor;

void main() {
    float distancePx = length(localPx);

    float edgeFeatherPx = max(featherPx, 1e-4);
    float coverage = 1.0 - smoothstep(radiusPx - edgeFeatherPx, radiusPx + edgeFeatherPx, distancePx);

    if (coverage <= 0.0) {
        discard;
    }

    outColor = vec4(color.rgb, color.a * coverage);
}
