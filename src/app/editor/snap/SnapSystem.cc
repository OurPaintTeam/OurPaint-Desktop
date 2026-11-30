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
#include "geometry/intersections/LineLineIntersection.h"
#include "geometry/primitives/RayAlgorithms.h"
#include "geometry/primitives/SegmentAlgorithms.h"
#include "geometry/primitives/VectorMath.h"

#include <vector>
#include <algorithm>
#include "algorithms/SnapObjectUtils.h"

#include "SnapRequest.h"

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
    if (request.activeObjects.size() > 2) {
        return std::nullopt;
    }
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
    if ((mask & SnapMask::Direction) != SnapMask::None) {
        auto found = collectors::direction::collect(request, sketch_, camera_);
        candidates.insert(candidates.end(), found.begin(), found.end());
    }
    if (hasSnap(mask, SnapMask::Tangent)) {
        auto found = collectors::tangent::collect(request, sketch_, camera_);
        candidates.insert(candidates.end(), found.begin(), found.end());
    }
    resolution::resolveRayEvents(candidates, request, sketch_, camera_);
    auto selected = resolution::selectCandidate(std::move(candidates), camera_);
    if (!selected) {
        return std::nullopt;
    }

    // The collectors attach ray metadata only for eligible active sources.
    // Preserve up to two independently participating rays in the public result.
    if (!selected->participatingRays.empty()) {
        selected->result.raysSnap.firstRaySnap = selected->participatingRays[0];
    }
    if (selected->participatingRays.size() > 1) {
        selected->result.raysSnap.secondRaySnap = selected->participatingRays[1];
    }
    auto appendDisplayedRay = [&](RaySnap& raySnap) {
        if (raySnap.type == TypeRays::None) {
            return;
        }
        if (request.primitive == PrimitiveType::Line && request.drawState == DrawState::End &&
            !request.anchors.empty()) {
            const core::sketch::Vec2 anchor{request.anchors.front().position.position.x,
                                            request.anchors.front().position.position.y};
            if (geometry::math::distance(anchor, raySnap.ray.start) > 1e-8 &&
                geometry::primitives::isPointOnRay(anchor, raySnap.ray, 1e-8, 1e-7)) {
                const core::sketch::Line2 newSegment{anchor, selected->result.point.position};
                const auto hit = geometry::intersections::intersectLines(raySnap.ray, newSegment, false);
                if (hit && hit->u >= -1e-8 && hit->u <= 1.0 + 1e-8) {
                    const auto onNewSegment = geometry::primitives::projectPointToLine(hit->point, newSegment);
                    if (onNewSegment && onNewSegment->parameter >= -1e-8 &&
                        onNewSegment->parameter <= 1.0 + 1e-8) {
                        raySnap.ray.end = hit->point;
                    }
                }
            }
        }
    };
    appendDisplayedRay(selected->result.raysSnap.firstRaySnap);
    appendDisplayedRay(selected->result.raysSnap.secondRaySnap);
    return selected;
}
}
