#ifndef OURPAINT_RENDER_BASE_H_
#define OURPAINT_RENDER_BASE_H_

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

#include <glm/glm.hpp>
#include <string>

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

inline std::uint8_t toByte(float channel) {
    return static_cast<std::uint8_t>(std::lround(std::clamp(channel, 0.0f, 1.0f) * 255.0f));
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

enum class DepthMode {
    Tested,
    AlwaysOnTop  // Skip depth tests and writes. Later layers can still draw over this one.
};

enum class CoordinateSpace {
    World,
    Screen  // Logical pixels from the top left. Z is NDC depth in [-1, 1].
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
    float radiusPx = 7.0f;     // Radius in logical pixels
    float featherPx = 0.5f;  // Half the transition width. Zero gives a hard edge.
};

struct Point {
    glm::vec3 position;
    PointStyle style;
};

struct StrokeStyle {
    Color color{};
    float halfWidth = 0.5f;
    float featherPx = 0.5f;
    StipplePattern pattern = StipplePattern::CONTINUOUS;
    float periodPx = 20.0f;

    bool operator==(const StrokeStyle& style) const {
        return color == style.color && eqFloat(halfWidth, style.halfWidth) && eqFloat(featherPx, style.featherPx) &&
               pattern == style.pattern && eqFloat(periodPx, style.periodPx);
    }
};

struct Edge {
    glm::vec3 start;
    glm::vec3 end;
    StrokeStyle style;
    float phasePx = 0.0f;
};

enum class TextHorizontalAlign {
    Left,
    Center,
    Right
};

enum class TextVerticalAlign {
    Top,
    Middle,
    Baseline,
    Bottom
};

struct TextStyle {
    double heightPx = 14.0;
    Color color{0.0f, 0.0f, 0.0f, 1.0f};
    TextHorizontalAlign hAlign = TextHorizontalAlign::Left;
    TextVerticalAlign vAlign = TextVerticalAlign::Baseline;
};

struct Text {
    std::string utf8Text;
    glm::vec3 anchor{};
    glm::vec2 offsetPx{};
    double rotationRad = 0.0;
    TextStyle style{};
};

struct EdgeId {
    uint32_t value = 0;
    auto operator<=>(const EdgeId&) const = default;
    explicit operator bool() const { return value != 0; }
};

struct PointId {
    uint32_t value = 0;
    auto operator<=>(const PointId&) const = default;
    explicit operator bool() const { return value != 0; }
};

struct TextId {
    std::uint32_t value = 0;
    auto operator<=>(const TextId&) const = default;
    explicit operator bool() const { return value != 0; }
};


struct LayerId {
    uint32_t value = 0;
    bool operator==(const LayerId&) const = default;
    explicit operator bool() const { return value != 0; }
};

struct LayerStyle {
    int order = 0;  // Ascending, with ties resolved by creation order.
    bool visible = true;

    DepthMode depthMode = DepthMode::Tested;
    CoordinateSpace space = CoordinateSpace::World;

    bool operator==(const LayerStyle&) const = default;
};

struct IdHash {
    template <typename T>
    std::size_t operator()(const T& id) const noexcept {
        return std::hash<uint32_t>{}(id.value);
    }
};

}


#endif // ! OURPAINT_RENDER_BASE_H_
