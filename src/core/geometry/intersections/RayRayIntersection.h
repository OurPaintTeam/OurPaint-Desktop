#ifndef OURPAINT_GEOMETRY_RAY_RAY_INTERSECTION_H
#define OURPAINT_GEOMETRY_RAY_RAY_INTERSECTION_H

#include <cmath>
#include <optional>

#include "geometry/primitives/VectorMath.h"

namespace geometry::intersections
{
    struct RayHit
    {
        Vec2 point;
        double firstParameter = 0.0;
        double secondParameter = 0.0;
    };

    // Intersects two forward rays. Each ray is represented by a non-degenerate Line2.
    inline std::optional<RayHit> intersectRays(
        const Line2& firstRay,
        const Line2& secondRay,
        double parameterTolerance = 1e-8,
        double angularTolerance = 1e-12) noexcept
    {
        if (!math::isFinite(firstRay) || !math::isFinite(secondRay) ||
            !std::isfinite(parameterTolerance) || parameterTolerance < 0.0 ||
            !std::isfinite(angularTolerance) || angularTolerance < 0.0)
        {
            return std::nullopt;
        }

        const Vec2 firstDirection = math::subtract(firstRay.end, firstRay.start);
        const Vec2 secondDirection = math::subtract(secondRay.end, secondRay.start);
        const double firstLength = math::length(firstDirection);
        const double secondLength = math::length(secondDirection);
        const double scale = firstLength * secondLength;
        if (!std::isfinite(scale) || scale <= 1e-18)
        {
            return std::nullopt;
        }

        const double denominator = math::cross(firstDirection, secondDirection);
        if (std::abs(denominator) <= angularTolerance * scale)
        {
            return std::nullopt;
        }

        const Vec2 delta = math::subtract(secondRay.start, firstRay.start);
        const double firstParameter = math::cross(delta, secondDirection) / denominator;
        const double secondParameter = math::cross(delta, firstDirection) / denominator;
        if (firstParameter < -parameterTolerance || secondParameter < -parameterTolerance)
        {
            return std::nullopt;
        }

        const Vec2 point = math::add(firstRay.start, math::multiply(firstDirection, firstParameter));
        if (!math::isFinite(point))
        {
            return std::nullopt;
        }

        return RayHit{point, firstParameter, secondParameter};
    }
} // namespace geometry::intersections

#endif  // OURPAINT_GEOMETRY_RAY_RAY_INTERSECTION_H
