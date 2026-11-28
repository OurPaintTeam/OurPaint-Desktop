#include "SnapCandidateSelector.h"

#include <algorithm>
#include <cmath>

#include "geometry/primitives/VectorMath.h"

namespace snap::resolution {
namespace {
bool samePoint(const SnapCandidate& a, const SnapCandidate& b) {
    const auto& pa = a.result.point.position;
    const auto& pb = b.result.point.position;
    return geometry::math::distance(pa, pb) <= 1e-8;
}

void appendCandidateSnaps(SnapResult& result, const SnapResult& source) {
    result.appendSnap(source.firstSnap);
    result.appendSnap(source.secondSnap);
    for (const auto& snap : source.additionalSnaps) {
        result.appendSnap(snap);
    }
}

}

std::optional<SnapCandidate> selectCandidate(std::vector<SnapCandidate> candidates) {
    candidates.erase(std::remove_if(candidates.begin(), candidates.end(), [](const SnapCandidate& candidate) {
        return candidate.result.empty || !std::isfinite(candidate.distancePixels) ||
               candidate.distancePixels < 0.0 || !std::isfinite(candidate.result.point.position.x) ||
               !std::isfinite(candidate.result.point.position.y);
    }), candidates.end());

    if (candidates.empty()) {
        return std::nullopt;
    }

    std::stable_sort(candidates.begin(), candidates.end(), [](const auto& a, const auto& b) {
        if (a.priority != b.priority) {
            return a.priority > b.priority;
        }
        return a.distancePixels < b.distancePixels;
    });

    SnapCandidate selected = candidates.front();
    for (const auto& candidate : candidates) {
        if (&candidate == &candidates.front()) {
            continue;
        }
        if (!samePoint(selected, candidate)) {
            continue;
        }
        appendCandidateSnaps(selected.result, candidate.result);
        for (const auto& guide : candidate.result.guides) {
            const bool duplicate = std::any_of(selected.result.guides.begin(), selected.result.guides.end(),
                [&](const auto& existing) {
                    return geometry::math::distance(existing.start, guide.start) <= 1e-9 &&
                           geometry::math::distance(existing.end, guide.end) <= 1e-8;
                });
            if (!duplicate) {
                selected.result.guides.push_back(guide);
            }
        }
    }

    return selected;
}
} // namespace snap::resolution
