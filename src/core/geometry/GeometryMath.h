#ifndef OURPAINT_GEOMETRY_MATH_H
#define OURPAINT_GEOMETRY_MATH_H

// Compatibility include for the canonical geometry math API.
#include "geometry/primitives/VectorMath.h"
#include "geometry/GeometryTypes.h"

namespace geometry
{
    inline constexpr double EPSILON = math::epsilon;
    using math::distance;
}

#endif  // OURPAINT_GEOMETRY_MATH_H
