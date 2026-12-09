#ifndef OURPAINT_SNAP_CAMERA_METRICS_H_
#define OURPAINT_SNAP_CAMERA_METRICS_H_

#include "../SnapSystem.h"
#include "SnapGeometryTypes.h"
#include "Camera2D.h"

namespace snap::util
{
    double distancePixels(const render::Camera2D& camera, Vec2 a, Vec2 b) noexcept;
    bool withinPixels(const render::Camera2D& camera, Vec2 a, Vec2 b, double tolerancePx) noexcept;
} // namespace snap::util

#endif // OURPAINT_SNAP_CAMERA_METRICS_H_
