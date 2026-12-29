#include "Midpoint.h"

#include "CameraMetrics.h"
#include "GeometryQueries.h"
#include "SnapObjectUtils.h"
#include "SnapPolicy.h"
#include "geometry/primitives/VectorMath.h"

#include <algorithm>

namespace snap::collectors::midpoint {
namespace {
constexpr double kTolerancePixels = kDefaultSnapTolerances.pointCapturePixels;
}


std::vector<SnapCandidate> collect(const SnapRequest& request,
                                   const core::sketch::Sketch& sketch,
                                   const app::SketchProjection& camera) {
    std::vector<SnapCandidate> candidates;
    const auto appendMidpoints = [&](const auto& entities) {
        if (!entities) {
            return;
        }

        for (const auto& entity : entities.value()) {
            const core::sketch::GeometryRef ref{entity.id, core::sketch::SubElement::Whole};
            if (util::isForbidden(ref, request.forbiddenObjects)) {
                continue;
            }

            const auto midpoint = util::midpointOf(entity);
            if (!midpoint) {
                continue;
            }
            const double distance = util::distancePixels(camera, request.cursor, *midpoint);
            if (distance > kTolerancePixels) {
                continue;
            }

            SnapCandidate candidate;
            candidate.result.empty = false;
            candidate.result.point = core::sketch::Point2{*midpoint};
            util::setSnapObjects(candidate.result.pointSnap, PointSnapTypes::Midpoint, ref);
            candidate.distancePixels = distance;
            candidate.priority = pointSnapPriority(PointSnapTypes::Midpoint);
            candidates.push_back(std::move(candidate));
        }
    };
    appendMidpoints(sketch.lines());
    appendMidpoints(sketch.arcs());
    return candidates;
}
} // namespace snap::collectors::midpoint