#include "SnapSystem.h"
#include "sketch/Sketch.h"
#include "algorithms/CoincidentCollector.h"
#include "algorithms/MidpointCollector.h"
#include "algorithms/IntersectionCollector.h"
#include "algorithms/AlignmentCollector.h"
#include "algorithms/DirectionCollector.h"
#include "algorithms/TangentCollector.h"
#include "SnapCandidateSelector.h"

namespace snap {
SnapSystem::SnapSystem(const core::sketch::Sketch& sketch, const render::Camera2D& camera)
    : sketch_(sketch), camera_(camera) {}

std::optional<SnapResult> SnapSystem::getSnapCandidates(const SnapRequest& request) const {
    auto candidate = parserRequest(request);
    if (!candidate) return std::nullopt;
    return candidate->result;
}

std::optional<SnapCandidate> SnapSystem::parserRequest(const SnapRequest& request) const {
    if (request.action != ActionType::Draw) return std::nullopt;
    return snapForDrawing(request);
}

std::optional<SnapCandidate> SnapSystem::snapForDrawing(const SnapRequest& request) const {
    const SnapMask mask = snapMaskFor(request.primitive, request.drawState);
    if (mask == SnapMask::None) return std::nullopt;

    std::vector<SnapCandidate> candidates;
    if (hasSnap(mask, SnapMask::Coincident)) {
        auto found = CoincidentCollector{}.collect(request, sketch_, camera_);
        candidates.insert(candidates.end(), found.begin(), found.end());
    }
    if (hasSnap(mask, SnapMask::Midpoint)) {
        auto found = MidpointCollector{}.collect(request, sketch_, camera_);
        candidates.insert(candidates.end(), found.begin(), found.end());
    }
    if (hasSnap(mask, SnapMask::Intersection)) {
        auto found = IntersectionCollector{}.collect(request, sketch_, camera_);
        candidates.insert(candidates.end(), found.begin(), found.end());
    }
    if (hasSnap(mask, SnapMask::Alignment) || hasSnap(mask, SnapMask::AlignmentCoincident)) {
        auto found = AlignmentCollector{}.collect(request, sketch_, camera_);
        candidates.insert(candidates.end(), found.begin(), found.end());
    }
    if ((mask & Direction) != SnapMask::None) {
        auto found = DirectionCollector{}.collect(request, sketch_, camera_);
        candidates.insert(candidates.end(), found.begin(), found.end());
    }
    if (hasSnap(mask, SnapMask::Tangent)) {
        auto found = TangentCollector{}.collect(request, sketch_, camera_);
        candidates.insert(candidates.end(), found.begin(), found.end());
    }
    return SnapCandidateSelector{}.select(std::move(candidates));
}
}
