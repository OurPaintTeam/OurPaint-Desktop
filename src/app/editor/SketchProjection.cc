#include "SketchProjection.h"

#include <cmath>
#include <limits>

namespace app {

bool SketchProjection::isPlanView() const {
    return camera_.isOrthographic() && glm::distance(camera_.forward(), glm::vec3(0, 0, -1)) < 1e-6f && glm::distance(camera_.up(), glm::vec3(0, 1, 0)) < 1e-6f;
}

glm::vec3 SketchProjection::sketchToWorld(glm::dvec2 point) { return {static_cast<float>(point.x), static_cast<float>(point.y), 0.0f}; }

std::optional<glm::dvec2> SketchProjection::sketchToScreen(glm::dvec2 point) const {
    constexpr double limit = std::numeric_limits<float>::max();
    if (!(std::abs(point.x) <= limit && std::abs(point.y) <= limit)) {
        return std::nullopt;
    }
    const auto projected = camera_.worldToScreen(sketchToWorld(point));
    if (!projected) {
        return std::nullopt;
    }
    return glm::dvec2(projected->screen);
}

std::optional<glm::dvec2> SketchProjection::screenToSketch(glm::dvec2 screen) const {
    if (!std::isfinite(screen.x) || !std::isfinite(screen.y)) {
        return std::nullopt;
    }
    glm::dvec3 origin;
    glm::dvec3 direction;
    if (camera_.isOrthographic()) {
        // Start on the target plane. Using the distant orthographic near plane as a
        // float origin would lose small cursor offsets at high magnification.
        origin = glm::dvec3(camera_.target()) + glm::dvec3(camera_.screenOffsetAtTarget(screen));
        direction = camera_.forward();
    } else {
        const auto ray = camera_.screenPointToRay(screen);
        origin = ray.origin;
        direction = ray.direction;
    }
    constexpr double parallelTolerance = 1e-6;
    if (std::abs(direction.z) < parallelTolerance) {
        return std::nullopt;
    }
    const auto hit = glm::dvec2(origin) - (origin.z / direction.z) * glm::dvec2(direction);
    // Apply the camera's near/far clipping in both modes. Keep off-screen XY for captured drags.
    if (!sketchToScreen(hit)) {
        return std::nullopt;
    }
    return hit;
}

}  // namespace app
