#ifndef OURPAINT_SNAP_GEOMETRY_REF_UTILS_H_
#define OURPAINT_SNAP_GEOMETRY_REF_UTILS_H_

#include <vector>

#include "../SnapSystem.h"
#include "SnapGeometryTypes.h"

namespace snap::util
{
    Vec2 toVec(Point2 point) noexcept;
    Point2 toPoint(Vec2 point) noexcept;
    Line2 toLine(Vec2 start, Vec2 end) noexcept;
    std::vector<GeometryRef> uniqueRefs(const std::vector<GeometryRef>& refs);
} // namespace snap::util

#endif // OURPAINT_SNAP_GEOMETRY_REF_UTILS_H_
