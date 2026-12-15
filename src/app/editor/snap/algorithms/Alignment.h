#ifndef OURPAINT_SNAP_ALIGNMENT_H_
#define OURPAINT_SNAP_ALIGNMENT_H_

#include <vector>

#include "../SnapCandidate.h"
#include "../SnapRequest.h"
#include "Camera2D.h"
#include "sketch/Sketch.h"

namespace snap::collectors::alignment {
std::vector<SnapCandidate> collect(
    const SnapRequest&          request,
    const core::sketch::Sketch& sketch,
    const render::Camera2D&     camera);
} // namespace snap::collectors::alignment

#endif // OURPAINT_SNAP_ALIGNMENT_H_
