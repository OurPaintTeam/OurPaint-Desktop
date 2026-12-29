#include "CameraMetrics.h"

#include <glm/geometric.hpp>
#include <limits>

namespace snap::util {
namespace {
glm::dvec2 toGlm(Vec2 point) noexcept {
    return {point.x, point.y};
}
}


double distancePixels(const app::SketchProjection& camera, Vec2 a, Vec2 b) noexcept {
    const auto screenA = camera.sketchToScreen(toGlm(a));
    const auto screenB = camera.sketchToScreen(toGlm(b));
    return screenA && screenB ? glm::length(*screenA - *screenB) : std::numeric_limits<double>::infinity();
}


bool withinPixels(const app::SketchProjection& camera, Vec2 a, Vec2 b, double tolerancePixels) noexcept {
    return tolerancePixels >= 0.0 && distancePixels(camera, a, b) <= tolerancePixels;
}
} // namespace snap::util