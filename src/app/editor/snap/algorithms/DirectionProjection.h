#ifndef OURPAINT_SNAP_DIRECTION_PROJECTION_H_
#define OURPAINT_SNAP_DIRECTION_PROJECTION_H_

#include <optional>

#include "../SnapSystem.h"
#include "SnapGeometryTypes.h"
#include "Camera2D.h"

namespace snap::util
{
    struct Projection
    {
        Vec2 point;
        double parameter = 0.0;
        double distancePixels = 0.0;
    };

    std::optional<Projection> projectCursorToDirection(
        Vec2 cursor, Vec2 origin, Vec2 direction, bool ray, const render::Camera2D& camera) noexcept;
} // namespace snap::util

#endif // OURPAINT_SNAP_DIRECTION_PROJECTION_H_
