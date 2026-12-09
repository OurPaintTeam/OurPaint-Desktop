#ifndef OURPAINT_GEOMETRY_VECTOR_MATH_H
#define OURPAINT_GEOMETRY_VECTOR_MATH_H

#include <cmath>

#include "geometry/models/GeometryModels.h"

namespace geometry::math
{
    inline constexpr double epsilon = 1e-9;

    inline Vec2 add(const Vec2& first, const Vec2& second) noexcept
    {
        return {first.x + second.x, first.y + second.y};
    }

    inline Vec2 subtract(const Vec2& first, const Vec2& second) noexcept
    {
        return {first.x - second.x, first.y - second.y};
    }

    inline Vec2 multiply(const Vec2& value, double scalar) noexcept
    {
        return {value.x * scalar, value.y * scalar};
    }

    inline Vec2 midpoint(const Line2& line) noexcept
    {
        return {(line.start.x + line.end.x) * 0.5, (line.start.y + line.end.y) * 0.5};
    }

    inline double dot(const Vec2& first, const Vec2& second) noexcept
    {
        return first.x * second.x + first.y * second.y;
    }

    inline double cross(const Vec2& first, const Vec2& second) noexcept
    {
        return first.x * second.y - first.y * second.x;
    }

    inline double lengthSquared(const Vec2& value) noexcept
    {
        return dot(value, value);
    }

    inline double distanceSquared(const Vec2& first, const Vec2& second) noexcept
    {
        return lengthSquared(subtract(first, second));
    }

    inline double length(const Vec2& value) noexcept
    {
        return std::sqrt(lengthSquared(value));
    }

    inline double distance(const Vec2& first, const Vec2& second) noexcept
    {
        return std::sqrt(distanceSquared(first, second));
    }

    inline bool isFinite(const Vec2& point) noexcept
    {
        return std::isfinite(point.x) && std::isfinite(point.y);
    }

    inline bool isFinite(const Line2& line) noexcept
    {
        return isFinite(line.start) && isFinite(line.end);
    }

    inline bool isFinite(const Circle2& circle) noexcept
    {
        return isFinite(circle.center) && std::isfinite(circle.radius) && circle.radius >= 0.0;
    }

    inline bool isFinite(const Arc2& arc) noexcept
    {
        return isFinite(arc.center) && isFinite(arc.start) && isFinite(arc.end);
    }

    inline bool isDegenerate(const Vec2& start, const Vec2& end) noexcept
    {
        return distanceSquared(start, end) <= epsilon * epsilon;
    }

    inline bool isDegenerate(const Line2& line) noexcept
    {
        return isDegenerate(line.start, line.end);
    }

    inline bool isOnSegment(double parameter) noexcept
    {
        return parameter >= -epsilon && parameter <= 1.0 + epsilon;
    }
}

#endif  // OURPAINT_GEOMETRY_VECTOR_MATH_H
