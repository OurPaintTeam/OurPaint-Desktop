#ifndef OURPAINT_ARC_INTERSECTION_H
#define OURPAINT_ARC_INTERSECTION_H

#include <cmath>

#include "geometry/primitives/ArcAlgorithms.h"
#include "geometry/intersections/CircleCircleIntersection.h"
#include "geometry/intersections/LineCircleIntersection.h"

namespace geometry::intersections
{
    inline bool pointOnArc(const Vec2& point, const Arc2& arc)
    {
        return primitives::isPointOnArc(point, arc, math::epsilon, math::epsilon);
    }

    inline Circle2 supportingCircle(const Arc2& arc)
    {
        return Circle2{arc.center, std::sqrt(math::distanceSquared(arc.center, arc.start))};
    }

    inline IntersectionPoints lineArc(const Line2& line, const Arc2& arc, bool lineAsSegment = true)
    {
        if (!primitives::arcRadius(arc))
        {
            return {};
        }
        auto candidates = lineCircle(line, supportingCircle(arc), lineAsSegment);
        IntersectionPoints result;
        for (const auto& p : candidates)
        {
            if (pointOnArc(Vec2{p.position}, arc))
            {
                result.push_back(p);
            }
        }
        return result;
    }

    inline IntersectionPoints circleArc(const Circle2& circle, const Arc2& arc)
    {
        if (!primitives::arcRadius(arc))
        {
            return {};
        }
        auto candidates = circleCircle(circle, supportingCircle(arc));
        IntersectionPoints result;
        for (const auto& p : candidates)
        {
            if (pointOnArc(Vec2{p.position}, arc))
            {
                result.push_back(p);
            }
        }
        return result;
    }

    inline IntersectionPoints arcArc(const Arc2& a, const Arc2& b)
    {
        if (!primitives::arcRadius(a) || !primitives::arcRadius(b))
        {
            return {};
        }
        auto candidates = circleCircle(supportingCircle(a), supportingCircle(b));
        IntersectionPoints result;
        for (const auto& p : candidates)
        {
            const Vec2 v{p.position};
            if (pointOnArc(v, a) && pointOnArc(v, b))
            {
                result.push_back(p);
            }
        }
        return result;
    }
} // namespace geometry::intersections

#endif  // OURPAINT_ARC_INTERSECTION_H
