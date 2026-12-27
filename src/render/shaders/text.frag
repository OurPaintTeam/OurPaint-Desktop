#version 330 core

uniform sampler2DArray glyphAtlas;

in vec2 uv;
flat in uint page;
flat in vec4 color;

out vec4 outColor;

void main() {
    float coverage = texture(
        glyphAtlas,
        vec3(uv, float(page))
    ).r;

    if (coverage <= 0.0) {
        discard;
    }

    outColor = vec4(color.rgb, color.a * coverage);
}