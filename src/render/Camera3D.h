#ifndef OURPAINT_RENDER_CAMERA_3D_H_
#define OURPAINT_RENDER_CAMERA_3D_H_

#include <cmath>
#include <limits>
#include <optional>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace render {

struct Viewport {
    int logicalWidth = 1;
    int logicalHeight = 1;
    double devicePixelRatio = 1.0;

    int framebufferWidth() const {
        return static_cast<int>(std::round(logicalWidth * devicePixelRatio));
    }

    int framebufferHeight() const {
        return static_cast<int>(std::round(logicalHeight * devicePixelRatio));
    }
};

enum class StandardView {
    // 6 faces
    Front, Back,
    Top, Bottom,
    Right, Left,

    // 12 edges
    FrontTop, FrontBottom, FrontRight, FrontLeft,
    BackTop,  BackBottom,  BackRight,  BackLeft,
    TopRight, TopLeft,     BottomRight, BottomLeft,

    // 8 isometrics
    FrontTopRight,    FrontTopLeft,
    FrontBottomRight, FrontBottomLeft,
    BackTopRight,     BackTopLeft,
    BackBottomRight,  BackBottomLeft
};

struct ProjectedPoint {
    glm::vec2 screen;  // Logical pixels from the top left.
    float depth;       // OpenGL NDC depth in [-1, 1].
};

struct Ray {
    glm::vec3 origin;  // Point on the near clipping plane.
    glm::vec3 direction;
    float tMax;
};

struct AABB {
    glm::vec3 min{std::numeric_limits<float>::max()};
    glm::vec3 max{std::numeric_limits<float>::lowest()};

    AABB() = default;
    AABB(const glm::vec3& min, const glm::vec3& max)
        : min(min), max(max) {}

    bool isValid() const {
        return glm::all(glm::lessThanEqual(min, max)) && !glm::any(glm::isinf(min)) && !glm::any(glm::isinf(max));
    }

    glm::vec3 center() const {
        return min * 0.5f + max * 0.5f;
    }

    glm::vec3 size() const {
        return max - min;
    }

    glm::vec3 extents() const {
        return max * 0.5f - min * 0.5f;
    }

    void expand(const glm::vec3& point) {
        min = glm::min(min, point);
        max = glm::max(max, point);
    }

    void expand(const AABB& other) {
        if (!other.isValid()) {
            return;
        }
        min = glm::min(min, other.min);
        max = glm::max(max, other.max);
    }
};

// Orbit Z-up camera
class Camera3D {
public:
    void setViewport(int logicalWidth, int logicalHeight, double devicePixelRatio = 1.0);
    const Viewport& viewport() const { return viewport_; }

    glm::vec3 position() const;
    glm::vec3 target() const;
    float distance() const;
    float aspectRatio() const;
    float worldUnitsPerPixel() const;  // At the target depth for perspective views.

    // Navigation
    void orbit(float deltaYaw, float deltaPitch);
    void pan(float dx, float dy);
    void zoom(float factor);
    void zoomToCursor(float factor, glm::vec2 cursor);

    void setStandardView(StandardView view);
    void alignToPlane(glm::vec3 center, glm::vec3 normal, glm::vec3 upHint);
    void fitAll(const AABB& bounds, float padding = 1.1f);

    void roll(float deltaAngleDegrees);
    void resetToHome(const AABB& bound);

    void setTarget(glm::vec3 target);

    // Reject points outside the depth range, but keep off-screen XY for clipping.
    std::optional<ProjectedPoint> worldToScreen(glm::vec3 point) const;
    // World-space offset from the target on the plane facing the camera at target depth.
    glm::vec3 screenOffsetAtTarget(glm::vec2 point) const;
    Ray screenPointToRay(glm::vec2 point) const;

    glm::vec3 forward() const;
    glm::vec3 right() const;
    glm::vec3 up() const;

    glm::mat4 viewMatrix() const;
    glm::mat4 projectionMatrix() const;
    glm::mat4 viewProjectionMatrix() const;

    void setPerspective();
    void setOrthographic();
    bool isOrthographic() const { return isOrthographic_; }

private:
    float nearClip() const;

    Viewport viewport_{};

    glm::vec3 target_{0.0f, 0.0f, 0.0f}; // orbit
    float distance_ =  3.0f;

    glm::quat orientation_ = glm::quatLookAtRH(glm::vec3(0, -1, 0), glm::vec3(0, 0, 1));

    bool isOrthographic_ = true;
    float fov_           = 45.0f;
    float nearPlane_     = 0.1f;
    float farPlane_      = 10000.0f;

    static constexpr float minDistance_ = 0.001f;
    float maxDistance_ = 1000.0f;
};

}

#endif // ! OURPAINT_RENDER_CAMERA_3D_H_
