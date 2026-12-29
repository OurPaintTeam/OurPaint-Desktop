#ifndef OURPAINT_SNAP_TYPES_H_
#define OURPAINT_SNAP_TYPES_H_

#include <cstdint>

namespace snap {
enum class ActionType { None, Draw, Move };


enum class PrimitiveType { None, Point, Line, Circle, Arc, Nurbs };


enum class DrawState { None, Center, Body, Start, End, Control };


// Point snap kinds and their priority order are defined independently from
// DirectionSnapTypes and TypeRays.
enum class PointSnapTypes {
    None, IndependentPoint, Quadrant, Endpoint,
    Midpoint, Intersection, Center, Body, ControlPoint, Tangent
};


enum class DirectionSnapTypes { None, Tangent, Horizontal, Vertical, Parallel, Perpendicular };


enum class TypeRays {
    None, HorizontalRay, VerticalRay, PerpendicularRay,
    TangentRay, CircleCenterRay, ContinuationRay, ArcMidpointRay
};
} // namespace snap

#endif  // OURPAINT_SNAP_TYPES_H_