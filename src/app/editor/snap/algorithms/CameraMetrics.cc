#include "CameraMetrics.h"

#include <glm/geometric.hpp>

namespace snap::util
{
    namespace
    {
        glm::dvec2 toGlm(Vec2 point) noexcept
        {
            return {point.x, point.y};
        }
    }

    double distancePixels(const render::Camera2D& camera, Vec2 a, Vec2 b) noexcept
    {
        const auto screenA = camera.worldToScreenLogical(toGlm(a));
        const auto screenB = camera.worldToScreenLogical(toGlm(b));
        return glm::length(screenA - screenB);
    }

    bool withinPixels(const render::Camera2D& camera, Vec2 a, Vec2 b, double tolerancePixels) noexcept
    {
        return tolerancePixels >= 0.0 && distancePixels(camera, a, b) <= tolerancePixels;
    }
} // namespace snap::util
