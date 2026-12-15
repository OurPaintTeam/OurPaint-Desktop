#ifndef OURPAINT_SNAP_TANGENT_H_
#define OURPAINT_SNAP_TANGENT_H_

#include <vector>

#include "../SnapCandidate.h"
#include "../SnapRequest.h"
#include "Camera2D.h"
#include "sketch/Sketch.h"

namespace snap::collectors::tangent {
std::vector<SnapCandidate> collect(
    const SnapRequest&          request,
    const core::sketch::Sketch& sketch,
    const render::Camera2D&     camera);
} // namespace snap::collectors::tangent

#endif // OURPAINT_SNAP_TANGENT_H_
