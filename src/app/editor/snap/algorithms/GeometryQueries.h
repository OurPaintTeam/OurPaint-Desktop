#ifndef OURPAINT_SNAP_GEOMETRY_QUERIES_H_
#define OURPAINT_SNAP_GEOMETRY_QUERIES_H_

#include <optional>

#include "../SnapSystem.h"
#include "SnapGeometryTypes.h"
#include "sketch/Sketch.h"

namespace snap::util
{
    std::optional<Vec2> closestPointOnGeometry(Vec2 cursor, const core::sketch::SketchGeometry& geometry);
    std::optional<Vec2> closestPointOnEntity(Vec2 cursor, const core::sketch::Sketch& sketch, GeometryRef ref);
    std::optional<Vec2> midpointOf(const SketchEntity& entity) noexcept;
} // namespace snap::util

#endif // OURPAINT_SNAP_GEOMETRY_QUERIES_H_
