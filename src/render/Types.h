#ifndef OURPAINT_RENDER_TYPES_H_
#define OURPAINT_RENDER_TYPES_H_

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

#include <glm/glm.hpp>

namespace render {

inline bool isZero(float x, float eps = 1e-6f) {
    return std::abs(x) <= eps;
}

constexpr bool eqFloat(
    float a,
    float b,
    float absEps = 1e-6f,
    float relEps = std::numeric_limits<float>::epsilon() * 4.0f)
{
    if (a == b) {
        return true;
    }

    const float diff = std::abs(a - b);

    if (diff <= absEps) {
        return true;
    }

    return diff <= relEps * std::max(std::abs(a), std::abs(b));
}


struct Color {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;

    bool operator==(const Color& style) const {
        return eqFloat(style.r, r) && eqFloat(style.g, g) && eqFloat(style.b, b) && eqFloat(style.a, a);
    };
};

enum class StipplePattern : uint32_t {
    CONTINUOUS,
    SHORT_DASH,
    DASH,
    LONG_DASH,
    DASH_DOT,
    DASH_DOT_DOT,
    DOT,
    FREEHAND,
    ZIGZAG,

    LAST = ZIGZAG
};

struct PointStyle {
    Color color{};
    float sizePx = 7.0f;     // Diameter in logical pixels at 50% coverage.
    float featherPx = 0.5f;  // Half the transition width. Zero gives a hard edge.
};

struct Point {
    glm::vec3 position;
    PointStyle style;
};

struct StrokeStyle {
    Color color{};
    float widthPx = 1.0f;
    float featherPx = 1.0f;
    StipplePattern pattern = StipplePattern::CONTINUOUS;
    float periodPx = 20.0f;

    bool operator==(const StrokeStyle& style) const {
        return color == style.color && eqFloat(widthPx, style.widthPx) && eqFloat(featherPx, style.featherPx) &&
               pattern == style.pattern && eqFloat(periodPx, style.periodPx);
    }
};

struct Edge {
    glm::vec3 start;
    glm::vec3 end;
    StrokeStyle style;
    float phasePx = 0.0f;
};

}


#endif // ! OURPAINT_RENDER_TYPES_H_
