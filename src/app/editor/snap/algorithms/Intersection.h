#ifndef OURPAINT_SNAP_INTERSECTION_H_
#define OURPAINT_SNAP_INTERSECTION_H_

#include <optional>
#include <vector>

#include "../SnapCandidate.h"
#include "../SnapRequest.h"
#include "SketchProjection.h"
#include "sketch/Sketch.h"

namespace snap::collectors::intersection {
std::vector<SnapCandidate> collect(
    const SnapRequest&          request,
    const core::sketch::Sketch& sketch,
    const app::SketchProjection&     camera,
    std::optional<core::sketch::GeometryRef> pickedObject);
} // namespace snap::collectors::intersection

#endif // OURPAINT_SNAP_INTERSECTION_H_
