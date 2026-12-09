#ifndef OURPAINT_RENDER_TYPES_H_
#define OURPAINT_RENDER_TYPES_H_

struct Color {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;
};

struct StrokeStyle {
    Color color{};
    float widthPx = 1.0f;
    float edgeSoftnessPx = 1.0f;
};

struct Edge {
    glm::vec3 start;
    glm::vec3 end;
    StrokeStyle style;
};


#endif // ! OURPAINT_RENDER_TYPES_H_