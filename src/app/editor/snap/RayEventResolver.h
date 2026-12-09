#ifndef OURPAINT_SNAP_RAY_EVENT_RESOLVER_H_
#define OURPAINT_SNAP_RAY_EVENT_RESOLVER_H_

#include <vector>

#include "SnapSystem.h"

namespace core::sketch
{
    class Sketch;
}

namespace render
{
    class Camera2D;
}

namespace snap::resolution
{
    // Adds intersections between the active guide ray, other guide rays and model geometry.
    void resolveRayEvents(
        std::vector<SnapCandidate>& candidates,
        const SnapRequest& request,
        const core::sketch::Sketch& sketch,
        const render::Camera2D& camera);
} // namespace snap::resolution

#endif // OURPAINT_SNAP_RAY_EVENT_RESOLVER_H_
