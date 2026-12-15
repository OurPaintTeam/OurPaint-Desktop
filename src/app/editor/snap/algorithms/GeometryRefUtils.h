#ifndef OURPAINT_SNAP_GEOMETRY_REF_UTILS_H_
#define OURPAINT_SNAP_GEOMETRY_REF_UTILS_H_

#include <vector>

#include "SnapGeometryTypes.h"
#include "SnapGeometryTypes.h"

namespace snap::util {
Point2            toPoint(const Vec2& vector) noexcept;
Vec2              toVec(const Point2& point) noexcept;
Line2                    toLine(Vec2 start, Vec2 end) noexcept;
std::vector<GeometryRef> uniqueRefs(const std::vector<GeometryRef>& refs);
} // namespace snap::util

#endif // OURPAINT_SNAP_GEOMETRY_REF_UTILS_H_
