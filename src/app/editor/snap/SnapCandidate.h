#ifndef OURPAINT_SNAP_CANDIDATE_H_
#define OURPAINT_SNAP_CANDIDATE_H_

#include <optional>
#include <vector>

#include "SnapResult.h"

namespace snap {
struct DirectionalConstraint {
    core::sketch::Vec2 origin{};
    core::sketch::Vec2 direction{};
    bool ray = true;
};


struct SoftPositionConstraint {
    core::sketch::Vec2 target{};
    double maxDisplacement = 0.0;
    std::optional<core::sketch::SketchGeometry> geometry;
};


struct SnapCandidate {
    SnapResult result;
    double distancePixels = 0.0;
    int priority = 0;
    int sourcePriority = 0;
    bool exactRayIntersection = false;
    std::vector<RaySnap> participatingRays;
    std::vector<DirectionalConstraint> directionalConstraints;
    std::vector<SoftPositionConstraint> softPositionConstraints;
};
} // namespace snap

#endif  // OURPAINT_SNAP_CANDIDATE_H_