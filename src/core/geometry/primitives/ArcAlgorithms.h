#ifndef OURPAINT_ARC_ALGORITHMS_H
#define OURPAINT_ARC_ALGORITHMS_H

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>

#include "geometry/primitives/VectorMath.h"

namespace geometry::primitives
{
    inline double normalizeAngle(double angle)
    {
        constexpr double kTwoPi = 2.0 * std::numbers::pi;
        angle = std::fmod(angle, kTwoPi);
        if (angle < 0.0)
        {
            angle += kTwoPi;
        }
        return angle;
    }

    inline double arcSweep(const Arc2& arc)
    {
        const double startAngle = std::atan2(arc.start.y - arc.center.y, arc.start.x - arc.center.x);
        const double endAngle = std::atan2(arc.end.y - arc.center.y, arc.end.x - arc.center.x);
        return normalizeAngle(endAngle - startAngle);
    }

    inline std::optional<double> arcRadius(const Arc2& arc)
    {
        if (!math::isFinite(arc))
        {
            return std::nullopt;
        }
        const double startRadius = math::distance(arc.center, arc.start);
        const double endRadius = math::distance(arc.center, arc.end);
        const double radiusScale = std::max({1.0, startRadius, endRadius});
        if (startRadius <= math::epsilon ||
            std::abs(startRadius - endRadius) > math::epsilon * radiusScale)
        {
            return std::nullopt;
        }
        return (startRadius + endRadius) * 0.5;
    }

    inline bool isPointOnArc(
        const Vec2& point,
        const Arc2& arc,
        double pointRadiusTolerance = math::epsilon,
        double sweepTolerance = math::epsilon)
    {
        if (!math::isFinite(point) || !std::isfinite(pointRadiusTolerance) ||
            pointRadiusTolerance < 0.0 || !std::isfinite(sweepTolerance) || sweepTolerance < 0.0)
        {
            return false;
        }
        const auto radius = arcRadius(arc);
        if (!radius)
        {
            return false;
        }
        const double pointRadius = math::distance(arc.center, point);
        if (std::abs(*radius - pointRadius) > pointRadiusTolerance * std::max(1.0, *radius))
        {
            return false;
        }
        const double sweep = arcSweep(arc);
        if (sweep <= math::epsilon || sweep >= 2.0 * std::numbers::pi - math::epsilon)
        {
            return false;
        }
        const double startAngle = std::atan2(arc.start.y - arc.center.y, arc.start.x - arc.center.x);
        const double pointAngle = std::atan2(point.y - arc.center.y, point.x - arc.center.x);
        return normalizeAngle(pointAngle - startAngle) <= sweep + sweepTolerance;
    }

    inline std::optional<Vec2> arcMidpoint(const Arc2& arc)
    {
        const auto radius = arcRadius(arc);
        if (!radius)
        {
            return std::nullopt;
        }
        const double a0 = std::atan2(arc.start.y - arc.center.y, arc.start.x - arc.center.x);
        const double a = a0 + arcSweep(arc) * 0.5;
        const double r = *radius;
        return Vec2{arc.center.x + r * std::cos(a), arc.center.y + r * std::sin(a)};
    }

    inline std::optional<Vec2> closestPointOnArc(const Vec2& cursor, const Arc2& arc)
    {
        if (!math::isFinite(cursor))
        {
            return std::nullopt;
        }
        const auto radius = arcRadius(arc);
        if (!radius)
        {
            return std::nullopt;
        }
        const double sweep = arcSweep(arc);
        if (sweep <= math::epsilon || sweep >= 2.0 * std::numbers::pi - math::epsilon)
        {
            return std::nullopt;
        }
        const Vec2 offset = math::subtract(cursor, arc.center);
        if (math::lengthSquared(offset) <= math::epsilon * math::epsilon)
        {
            return arc.start;
        }
        const double startAngle = std::atan2(arc.start.y - arc.center.y, arc.start.x - arc.center.x);
        const double cursorAngle = std::atan2(offset.y, offset.x);
        if (normalizeAngle(cursorAngle - startAngle) <= sweep)
        {
            return Vec2{arc.center.x + *radius * std::cos(cursorAngle), arc.center.y + *radius * std::sin(cursorAngle)};
        }
        return math::distanceSquared(cursor, arc.start) <= math::distanceSquared(cursor, arc.end)
                   ? std::optional<Vec2>{arc.start}
                   : std::optional<Vec2>{arc.end};
    }
} // namespace geometry::primitives

#endif  // OURPAINT_ARC_ALGORITHMS_H
