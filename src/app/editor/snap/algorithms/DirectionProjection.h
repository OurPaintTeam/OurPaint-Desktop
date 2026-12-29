#ifndef OURPAINT_SNAP_DIRECTION_PROJECTION_H_
#define OURPAINT_SNAP_DIRECTION_PROJECTION_H_

#include <optional>

#include "SnapGeometryTypes.h"
#include "SnapGeometryTypes.h"
#include "SketchProjection.h"

namespace snap::util {
struct Projection {
    Vec2   point;
    double parameter      = 0.0;
    double distancePixels = 0.0;
};

std::optional<Projection> projectCursorToDirection(
    Vec2 cursor, Vec2 origin, Vec2 direction, bool ray, const app::SketchProjection& camera) noexcept;
} // namespace snap::util

#endif // OURPAINT_SNAP_DIRECTION_PROJECTION_H_
