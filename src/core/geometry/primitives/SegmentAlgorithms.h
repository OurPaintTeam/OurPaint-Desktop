#ifndef OURPAINT_SEGMENT_ALGORITHMS_H
#define OURPAINT_SEGMENT_ALGORITHMS_H

#include <algorithm>
#include <optional>

#include "geometry/primitives/VectorMath.h"

namespace geometry::primitives
{
    struct LineProjection
    {
        Vec2 point;
        double parameter = 0.0;
    };

    inline std::optional<LineProjection> projectPointToLine(const Vec2& point, const Line2& line)
    {
        if (!math::isFinite(point) || !math::isFinite(line) || math::isDegenerate(line))
        {
            return std::nullopt;
        }

        const Vec2 direction = math::subtract(line.end, line.start);
        const Vec2 offset = math::subtract(point, line.start);
        const double parameter = math::dot(offset, direction) / math::lengthSquared(direction);
        const Vec2 projected = math::add(line.start, math::multiply(direction, parameter));
        if (!math::isFinite(projected) || !std::isfinite(parameter))
        {
            return std::nullopt;
        }
        return LineProjection{projected, parameter};
    }

    inline std::optional<Vec2> closestPointOnSegment(const Vec2& cursor, const Line2& line)
    {
        if (!math::isFinite(cursor) || !math::isFinite(line))
        {
            return std::nullopt;
        }
        const Vec2 direction = math::subtract(line.end, line.start);
        const double lengthSquared = math::lengthSquared(direction);
        if (lengthSquared <= math::epsilon * math::epsilon)
        {
            return line.start;
        }
        const auto projection = projectPointToLine(cursor, line);
        if (!projection)
        {
            return std::nullopt;
        }
        const double parameter = std::clamp(projection->parameter, 0.0, 1.0);
        return math::add(line.start, math::multiply(direction, parameter));
    }
} // namespace geometry::primitives

#endif  // OURPAINT_SEGMENT_ALGORITHMS_H
