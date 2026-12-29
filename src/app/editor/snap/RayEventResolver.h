#ifndef OURPAINT_SNAP_RAY_EVENT_RESOLVER_H_
#define OURPAINT_SNAP_RAY_EVENT_RESOLVER_H_

#include <vector>

#include "SnapCandidate.h"
#include "SnapPolicy.h"
#include "SnapRequest.h"

namespace app {
class SketchProjection;
}

namespace snap::resolution {
// Adds exact intersections between participating guide rays only.
void resolveRayEvents(std::vector<SnapCandidate>& candidates, const SnapRequest& request, const app::SketchProjection& camera,
                      const SnapPolicy& policy);
}  // namespace snap::resolution

#endif  // OURPAINT_SNAP_RAY_EVENT_RESOLVER_H_
