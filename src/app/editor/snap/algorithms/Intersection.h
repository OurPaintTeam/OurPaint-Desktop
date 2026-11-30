#ifndef OURPAINT_SNAP_INTERSECTION_H_
#define OURPAINT_SNAP_INTERSECTION_H_

#include <vector>

#include "../SnapSystem.h"
#include "Camera2D.h"
#include "sketch/Sketch.h"

namespace snap::collectors::intersection
{
    std::vector<SnapCandidate> collect(
        const SnapRequest& request,
        const core::sketch::Sketch& sketch,
        const render::Camera2D& camera);
} // namespace snap::collectors::intersection

#endif // OURPAINT_SNAP_INTERSECTION_H_
