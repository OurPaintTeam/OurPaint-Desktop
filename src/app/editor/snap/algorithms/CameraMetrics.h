#ifndef OURPAINT_SNAP_CAMERA_METRICS_H_
#define OURPAINT_SNAP_CAMERA_METRICS_H_

#include "SnapGeometryTypes.h"
#include "SnapGeometryTypes.h"
#include "SketchProjection.h"

namespace snap::util {
double distancePixels(const app::SketchProjection& camera, Vec2 a, Vec2 b) noexcept;
bool   withinPixels(const app::SketchProjection& camera, Vec2 a, Vec2 b, double tolerancePx) noexcept;
} // namespace snap::util

#endif // OURPAINT_SNAP_CAMERA_METRICS_H_
