#version 330 core

layout(location = 0) in vec3 position;
layout(location = 1) in vec2 sizeAndFeatherPx;
layout(location = 2) in vec4 instanceColor;

uniform mat4 mvp;
uniform vec2 viewportPx;

noperspective out vec2 localPx;
flat out vec4 color;
flat out float radiusPx;
flat out float featherPx;

const vec2 corners[4] = vec2[4](
    vec2(-1.0, -1.0),
    vec2(+1.0, -1.0),
    vec2(-1.0, +1.0),
    vec2(+1.0, +1.0)
);

void main() {
    vec4 center = mvp * vec4(position, 1.0);
    localPx = vec2(0.0);
    color = instanceColor;
    radiusPx = sizeAndFeatherPx.x * 0.5;
    featherPx = max(sizeAndFeatherPx.y, 0.0);
    if (center.w <= 0.0 || radiusPx <= 0.0 || color.a <= 0.0) {
        gl_Position = vec4(0.0, 0.0, 2.0, 1.0);
        return;
    }

    // Include the outer half of the fade in the billboard.
    localPx = corners[gl_VertexID] * (radiusPx + featherPx);
    center.xy += 2.0 * localPx / viewportPx * center.w;
    gl_Position = center;
}
