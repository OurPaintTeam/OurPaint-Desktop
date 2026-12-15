#ifndef OURPAINT_SNAP_SKETCH_GEOMETRY_PROVIDER_H_
#define OURPAINT_SNAP_SKETCH_GEOMETRY_PROVIDER_H_

#include <optional>
#include <vector>

#include "SnapGeometryTypes.h"
#include "SnapGeometryTypes.h"
#include "sketch/Sketch.h"

namespace snap::util {
std::optional<SketchEntity>                 findEntity(const core::sketch::Sketch& sketch, core::sketch::EntityId id);
std::optional<core::sketch::SketchGeometry> geometryOf(const core::sketch::Sketch& sketch, GeometryRef ref);
std::vector<core::sketch::PointElement>     pointElements(
    const core::sketch::Sketch&     sketch,
    const std::vector<GeometryRef>& forbidden);
} // namespace snap::util

#endif // OURPAINT_SNAP_SKETCH_GEOMETRY_PROVIDER_H_
