#ifndef OURPAINT_CIRCLE_ALGORITHMS_H
#define OURPAINT_CIRCLE_ALGORITHMS_H

#include <optional>

#include "geometry/primitives/VectorMath.h"

namespace geometry::primitives
{
    inline std::optional<Vec2> closestPointOnCircle(const Vec2& cursor, const Circle2& circle)
    {
        if (!math::isFinite(cursor) || !math::isFinite(circle))
        {
            return std::nullopt;
        }
        const Vec2 offset = math::subtract(cursor, circle.center);
        const double length2 = math::lengthSquared(offset);
        if (length2 <= math::epsilon * math::epsilon)
        {
            return Vec2{circle.center.x + circle.radius, circle.center.y};
        }
        const double scale = circle.radius / std::sqrt(length2);
        return Vec2{circle.center.x + offset.x * scale, circle.center.y + offset.y * scale};
    }
} // namespace geometry::primitives

#endif  // OURPAINT_CIRCLE_ALGORITHMS_H
