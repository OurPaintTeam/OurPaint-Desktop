#version 330 core

layout(location = 0) in vec3 aAnchor;
layout(location = 1) in vec4 aRectPx;      // xy = min, zw = size
layout(location = 2) in vec4 aTransform;   // xy = offset, zw = cos/sin
layout(location = 3) in vec4 aUvBounds;    // xy = uvMin, zw = uvMax
layout(location = 4) in uint aPage;
layout(location = 5) in vec4 aColor;       // normalized RGBA8 -> vec4

uniform mat4 viewProj;
uniform vec2 viewportPx;

out vec2 uv;
flat out uint page;
flat out vec4 color;

const vec2 CORNERS[4] = vec2[4](
    vec2(0.0, 0.0),
    vec2(1.0, 0.0),
    vec2(0.0, 1.0),
    vec2(1.0, 1.0)
);

void main() {
    vec2 corner = CORNERS[gl_VertexID];

    uv = mix(aUvBounds.xy, aUvBounds.zw, corner);
    page = aPage;
    color = aColor;

    vec4 clip = viewProj * vec4(aAnchor, 1.0);

    if (clip.w <= 0.0 || abs(clip.z) > clip.w) {
        gl_Position = vec4(0.0, 0.0, 2.0, 1.0);
        return;
    }

    vec2 local = aRectPx.xy + corner * aRectPx.zw;

    float c = aTransform.z;
    float s = aTransform.w;

    vec2 delta = aTransform.xy + mat2(c, s, -s, c) * local;

    clip.xy += vec2(2.0, -2.0) * delta / viewportPx * clip.w;

    gl_Position = clip;
}

