// Screen-Space Projected Quad Lines
#version 330 core

layout(location = 0) in vec3 a;
layout(location = 1) in vec3 b;
layout(location = 2) in vec4 stroke;  // Phase, halfWidthPx, period, feather.
layout(location = 3) in vec4 instanceColor;
layout(location = 4) in uint instancePattern;

uniform mat4 viewProj;
uniform vec2 viewportPx;

noperspective out vec3 localPx;
flat out vec4 color;
flat out float halfWidthPx;
flat out float featherPx;
flat out float periodPx;
flat out uint patternLayer;

void main() {
    // All eight vertices of an invisible segment collapse outside the clip volume.
    gl_Position = vec4(0.0, 0.0, 2.0, 1.0);

    localPx = vec3(0.0);
    color = instanceColor;
    halfWidthPx = stroke.y;
    periodPx = stroke.z > 0.0 ? stroke.z : 1.0;
    featherPx = max(stroke.w, 0.0);
    patternLayer = stroke.z > 0.0 ? instancePattern : 0u;

    if (halfWidthPx <= 0.0 || color.a <= 0.0) {
        return;
    }

    vec4 start = viewProj * vec4(a, 1.0);
    vec4 end = viewProj * vec4(b, 1.0);

    // Clip the center line against z = -w before doing the perspective divide.
    float da = start.z + start.w;
    float db = end.z + end.w;
    if (da < 0.0 && db < 0.0) {
        return;
    }
    if (da < 0.0) {
        start = mix(start, end, da / (da - db));
    } else if (db < 0.0) {
        end = mix(end, start, db / (db - da));
    }
    if (start.w <= 0.0 || end.w <= 0.0) {
        return;
    }

    vec2 startNdc = start.xy / start.w;
    vec2 endNdc   = end.xy / end.w;

    vec2 deltaNdc = endNdc - startNdc;

    vec2 deltaPx = deltaNdc * (0.5 * viewportPx);


    float lengthPx = length(deltaPx);
    if (lengthPx < 0.0001) {
        return;
    }
    vec2 tangent = deltaPx / lengthPx;
    vec2 normal = vec2(-tangent.y, tangent.x);

    // Four pairs in strip order: start cap, start, end, end cap.
    int column = gl_VertexID / 2;
    bool atEnd = column >= 2;
    float side = gl_VertexID % 2 == 0 ? 1.0 : -1.0;
    float cap = column == 0 ? -1.0 : (column == 3 ? 1.0 : 0.0);
    vec4 vertex = atEnd ? end : start;
    float extent = halfWidthPx + featherPx;

    vec2 offsetPx = (cap * tangent + side * normal) * extent;
    vec2 offsetNdc = 2.0 * offsetPx / viewportPx;

    vertex.xy += offsetNdc * vertex.w;
    gl_Position = vertex;

    localPx = vec3(cap * extent, side * extent, stroke.x + (atEnd ? lengthPx : 0.0));
}
