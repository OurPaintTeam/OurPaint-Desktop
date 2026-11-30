#include "SnapCandidateSelector.h"

#include <algorithm>
#include <cmath>

#include "geometry/primitives/VectorMath.h"
#include "geometry/primitives/SegmentAlgorithms.h"

namespace snap::resolution {
namespace {
bool canSharePoint(const SnapCandidate& selected, const SnapCandidate& candidate,
                   const render::Camera2D&) {
    const geometry::Vec2 sharedPoint{
        selected.result.point.position.x,
        selected.result.point.position.y};
    const geometry::Vec2 candidatePoint{
        candidate.result.point.position.x,
        candidate.result.point.position.y};
    if (geometry::math::distance(sharedPoint, candidatePoint) > 1e-8) {
        return false;
    }

    for (const auto& ray : candidate.participatingRays) {
        const auto projection = geometry::primitives::projectPointToLine(sharedPoint, ray.ray);
        if (!projection || projection->parameter < -1e-8 || projection->parameter > 1.0 + 1e-8 ||
            geometry::math::distance(sharedPoint, projection->point) > 1e-8) {
            return false;
        }
    }
    return true;
}

void appendCandidateSnaps(SnapResult& result, const SnapResult& source) {
    if (result.pointSnap.kind == PointSnapTypes::None) {
        result.pointSnap = source.pointSnap;
    }
    if (result.directionSnap.kind == DirectionSnapTypes::None) {
        result.directionSnap = source.directionSnap;
    }

}
}

std::optional<SnapCandidate> selectCandidate(
    std::vector<SnapCandidate> candidates, const render::Camera2D& camera) {
    candidates.erase(std::remove_if(candidates.begin(), candidates.end(), [](const SnapCandidate& candidate) {
        return candidate.result.empty || !std::isfinite(candidate.distancePixels) ||
               candidate.distancePixels < 0.0 || !std::isfinite(candidate.result.point.position.x) ||
               !std::isfinite(candidate.result.point.position.y);
    }), candidates.end());
    if (candidates.empty()) {
        return std::nullopt;
    }

    // A real PointSnap wins a conflict against a direction-only projection.
    // Within a family, collectors provide the documented type priority.
    std::stable_sort(candidates.begin(), candidates.end(), [](const auto& a, const auto& b) {
        const bool aPoint = a.result.pointSnap.kind != PointSnapTypes::None;
        const bool bPoint = b.result.pointSnap.kind != PointSnapTypes::None;
        if (aPoint != bPoint) {
            return aPoint;
        }
        if (a.priority != b.priority) {
            return a.priority > b.priority;
        }
        return a.distancePixels < b.distancePixels;
    });

    SnapCandidate selected = candidates.front();
    for (std::size_t i = 1; i < candidates.size(); ++i) {
        const auto& candidate = candidates[i];
        if (!canSharePoint(selected, candidate, camera)) {
            continue;
        }
        appendCandidateSnaps(selected.result, candidate.result);
        for (const auto& ray : candidate.participatingRays) {
            const bool duplicate = std::any_of(selected.participatingRays.begin(), selected.participatingRays.end(),
                [&](const auto& existing) { return existing.sourceObject == ray.sourceObject &&
                    existing.type == ray.type &&
                    geometry::math::distance(existing.ray.start, ray.ray.start) <= 1e-8 &&
                    geometry::math::distance(existing.ray.end, ray.ray.end) <= 1e-8; });
            if (!duplicate && selected.participatingRays.size() < 2) {
                selected.participatingRays.push_back(ray);
            }
        }
    }
    return selected;
}
} // namespace snap::resolution
