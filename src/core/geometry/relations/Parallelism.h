#pragma once

#include <cmath>

#include "geometry/primitives/VectorMath.h"

namespace geometry::relations
{
    // True when two direction vectors are parallel or anti-parallel.
    // angularToleranceRadians is an angular tolerance, not a distance tolerance.
    inline bool areParallel(const Vec2& a, const Vec2& b, double angularToleranceRadians = 1e-6) noexcept
    {
        const double aLength = math::length(a);
        const double bLength = math::length(b);
        if (aLength <= 1e-12 || bLength <= 1e-12)
        {
            return false;
        }

        const double normalizedCross = std::abs(math::cross(a, b)) / (aLength * bLength);
        return normalizedCross <= std::sin(angularToleranceRadians);
    }

    // Convenience overload for a tolerance specified in degrees.
    inline bool areParallelDegrees(const Vec2& a, const Vec2& b, double angularToleranceDegrees = 0.1) noexcept
    {
        constexpr double kPi = 3.14159265358979323846;
        return areParallel(a, b, angularToleranceDegrees * kPi / 180.0);
    }
} // namespace geometry::relations
