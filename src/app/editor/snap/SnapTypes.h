#ifndef OURPAINT_SNAP_TYPES_H_
#define OURPAINT_SNAP_TYPES_H_

#include <cstdint>

namespace snap
{
    enum class ActionType { None, Draw, Move };

    enum class PrimitiveType { None, Point, Line, Circle, Arc };

    enum class DrawState { None, Center, Body, Start, End };

    enum class TypeRays
    {
        None, HorizontalRay, VerticalRay, PerpendicularRay, TangentRay,
        CircleCenterRay, ContinuationRay
    };

    enum class PointSnapTypes { None, Coincident, Midpoint, Intersection };

    enum class DirectionSnapTypes { None, Tangent, Horizontal, Vertical, Parallel, Perpendicular };
} // namespace snap
#endif
