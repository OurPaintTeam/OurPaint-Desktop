#ifndef OURPAINT_GEOMETRY_RAY_ALGORITHMS_H
#define OURPAINT_GEOMETRY_RAY_ALGORITHMS_H

#include <cmath>

#include "geometry/primitives/VectorMath.h"

namespace geometry::primitives
{
    // Returns true when point lies on the forward half-line represented by Line2.
    inline bool isPointOnRay(
        const Vec2& point,
        const Line2& ray,
        double parameterTolerance = 1e-8,
        double perpendicularTolerance = 1e-7) noexcept
    {
        if (!math::isFinite(point) || !math::isFinite(ray) ||
            !std::isfinite(parameterTolerance) || parameterTolerance < 0.0 ||
            !std::isfinite(perpendicularTolerance) || perpendicularTolerance < 0.0)
        {
            return false;
        }

        const Vec2 direction = math::subtract(ray.end, ray.start);
        const double directionLengthSquared = math::lengthSquared(direction);
        if (directionLengthSquared <= math::epsilon * math::epsilon)
        {
            return false;
        }

        const Vec2 offset = math::subtract(point, ray.start);
        const double parameter = math::dot(offset, direction) / directionLengthSquared;
        const double perpendicularDistance = std::abs(math::cross(offset, direction)) /
            std::sqrt(directionLengthSquared);
        return parameter >= -parameterTolerance &&
            perpendicularDistance <= perpendicularTolerance;
    }
} // namespace geometry::primitives

#endif  // OURPAINT_GEOMETRY_RAY_ALGORITHMS_H
