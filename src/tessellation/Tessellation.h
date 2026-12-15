#ifndef OURPAINT_TESSELLATION_H_
#define OURPAINT_TESSELLATION_H_

#include <vector>

#include "sketch/SketchTypes.h"

namespace tessellation {

// Ordered, connected segments in local sketch coordinates. maxDeviation is a
// positive, finite chord tolerance in sketch units. Invalid inputs return no
// segments. Zero-length chords are omitted. Subdivision may stop short of the
// tolerance at 65,536 chords per curve, budgeted equally across NURBS spans
// with a minimum budget of one chord per nonempty span.
using Polyline = std::vector<core::sketch::Line2>;

// Counterclockwise from the positive X axis, including the closing edge.
Polyline tessellateCircle(const core::sketch::Circle2& circle, double maxDeviation);

// Counterclockwise from start to end. For unsolved arcs, the start defines
// the radius and the end defines the final direction.
Polyline tessellateArc(const core::sketch::Arc2& arc, double maxDeviation);

// Positive weights and expanded knots, over [knots[degree], knots[controlPoints.size()]].
Polyline tessellateNurbs(const core::sketch::NurbsCurve2& curve, double maxDeviation);

}  // namespace tessellation

#endif  // OURPAINT_TESSELLATION_H_
