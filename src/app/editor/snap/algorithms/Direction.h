#ifndef OURPAINT_SNAP_DIRECTION_H_
#define OURPAINT_SNAP_DIRECTION_H_

#include <optional>
#include <vector>

#include "../SnapCandidate.h"
#include "../SnapRequest.h"
#include "SketchProjection.h"
#include "sketch/Sketch.h"

namespace snap::collectors::direction {
std::vector<SnapCandidate> collect(
    const SnapRequest&          request,
    const core::sketch::Sketch& sketch,
    const app::SketchProjection&     camera,
    std::optional<core::sketch::GeometryRef> pickedObject);
} // namespace snap::collectors::direction

#endif // OURPAINT_SNAP_DIRECTION_H_
