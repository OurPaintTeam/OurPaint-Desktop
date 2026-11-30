#ifndef OURPAINT_SNAP_COLLECTOR_UTILS_H_
#define OURPAINT_SNAP_COLLECTOR_UTILS_H_

// Compatibility facade. New code should include the narrow header it needs.
#include "SnapGeometryTypes.h"
#include "CameraMetrics.h"
#include "DirectionProjection.h"
#include "GeometryQueries.h"
#include "GeometryRefUtils.h"
#include "SketchGeometryProvider.h"
#include "SnapObjectUtils.h"

#include "geometry/primitives/VectorMath.h"

namespace snap::util
{
    // Compatibility aliases for existing collector call sites.
    using geometry::math::add;
    using geometry::math::subtract;
    using geometry::math::multiply;
    using geometry::math::dot;
    using geometry::math::cross;
    using geometry::math::lengthSquared;
    using geometry::math::length;
    using geometry::math::distance;
    using geometry::math::isFinite;
}

#endif // OURPAINT_SNAP_COLLECTOR_UTILS_H_
