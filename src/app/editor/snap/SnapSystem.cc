#include "SnapSystem.h"

#include "RayEventResolver.h"
#include "SnapCandidateSelector.h"
#include "algorithms/Coincident.h"
#include "algorithms/Intersection.h"
#include "algorithms/Midpoint.h"
#include "algorithms/Alignment.h"
#include "algorithms/Direction.h"
#include "algorithms/Tangent.h"
#include "Camera2D.h"
#include "sketch/Sketch.h"

#include <vector>

namespace snap {

SnapSystem::SnapSystem(const core::sketch::Sketch& sketch, const render::Camera2D& camera)
    : sketch_(sketch), camera_(camera) {
}

std::optional<SnapResult> SnapSystem::getSnapCandidates(const SnapRequest& request) const {
    auto candidate = parseRequest(request);
    if (!candidate) {
        return std::nullopt;
    }
    return candidate->result;
}

std::optional<SnapCandidate> SnapSystem::parseRequest(const SnapRequest& request) const {
    if (request.action != ActionType::Draw) {
        return std::nullopt;
    }
    return snapForDrawing(request);
}

std::optional<SnapCandidate> SnapSystem::snapForDrawing(const SnapRequest& request) const {
    const SnapMask mask = snapMaskFor(request.primitive, request.drawState);
    if (mask == SnapMask::None) {
        return std::nullopt;
    }

    std::vector<SnapCandidate> candidates;
    if (hasSnap(mask, SnapMask::Coincident)) {
        auto found = collectors::coincident::collect(request, sketch_, camera_);
        candidates.insert(candidates.end(), found.begin(), found.end());
    }
    if (hasSnap(mask, SnapMask::Midpoint)) {
        auto found = collectors::midpoint::collect(request, sketch_, camera_);
        candidates.insert(candidates.end(), found.begin(), found.end());
    }
    if (hasSnap(mask, SnapMask::Intersection)) {
        auto found = collectors::intersection::collect(request, sketch_, camera_);
        candidates.insert(candidates.end(), found.begin(), found.end());
    }
    if (hasSnap(mask, SnapMask::Alignment) || hasSnap(mask, SnapMask::AlignmentCoincident)) {
        auto found = collectors::alignment::collect(request, sketch_, camera_);
        candidates.insert(candidates.end(), found.begin(), found.end());
    }
    if ((mask & Direction) != SnapMask::None) {
        auto found = collectors::direction::collect(request, sketch_, camera_);
        candidates.insert(candidates.end(), found.begin(), found.end());
    }
    if (hasSnap(mask, SnapMask::Tangent)) {
        auto found = collectors::tangent::collect(request, sketch_, camera_);
        candidates.insert(candidates.end(), found.begin(), found.end());
    }
    resolution::resolveRayEvents(candidates, request, sketch_, camera_);
    return resolution::selectCandidate(std::move(candidates));
}
}
