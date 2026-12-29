#include "RayEventResolver.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>
#include <vector>

#include "SketchProjection.h"
#include "SnapPolicy.h"
#include "algorithms/CameraMetrics.h"
#include "geometry/intersections/RayRayIntersection.h"
#include "geometry/primitives/RayAlgorithms.h"
#include "geometry/primitives/SegmentAlgorithms.h"
#include "geometry/primitives/VectorMath.h"

namespace snap::resolution {
namespace {
bool isRayCandidate(const SnapCandidate& candidate) noexcept {
    // Only collectors that originate from active model objects attach this
    // metadata. A DirectionSnap projection alone is not a RaysSnap.
    return !candidate.participatingRays.empty();
}


void addRayEvent(std::vector<SnapCandidate>& candidates, const SnapRequest& request, const app::SketchProjection& camera,
                 const SnapCandidate& selectedCandidate,
                 const core::sketch::Line2& selectedRay, core::sketch::Vec2 point, const SnapCandidate& otherCandidate, const core::sketch::Line2* otherRay,
                 int priority, const SnapPolicy& policy) {
    if (geometry::math::distance(point, selectedRay.start) <= policy.tolerances.worldGeometryEpsilon) {
        return;
    }
    const double distancePixels = util::distancePixels(camera, point, request.cursor);
    if (distancePixels > policy.tolerances.circleSquareCapturePixels) {
        return;
    }

    SnapCandidate event;
    event.result.empty = false;
    event.result.point = core::sketch::Point2{point};
    event.result.appendSnap(selectedCandidate.result.pointSnap);
    event.result.appendSnap(selectedCandidate.result.directionSnap);
    event.result.appendSnap(otherCandidate.result.pointSnap);

    // RaysIntersection is represented by the two ray records. Keep at most
    // one genuine DirectionSnap; internal Alignment markers are not public
    // direction constraints.
    const auto isPublicDirection = [](DirectionSnapTypes kind) {
        return kind != DirectionSnapTypes::None;
    };
    event.result.directionSnap = DirectionSnap{};
    if (isPublicDirection(selectedCandidate.result.directionSnap.kind)) {
        event.result.directionSnap = selectedCandidate.result.directionSnap;
    } else if (isPublicDirection(otherCandidate.result.directionSnap.kind)) {
        event.result.directionSnap = otherCandidate.result.directionSnap;
    }

    if (!selectedCandidate.participatingRays.empty()) {
        auto selectedRaySnap = selectedCandidate.participatingRays.front();
        selectedRaySnap.ray.end = point;
        event.participatingRays.push_back(selectedRaySnap);
    }
    if (otherRay != nullptr && !otherCandidate.participatingRays.empty()) {
        auto otherRaySnap = otherCandidate.participatingRays.front();
        otherRaySnap.ray.end = point;
        event.participatingRays.push_back(otherRaySnap);
    }
    event.distancePixels = distancePixels;
    event.priority = priority + 1;
    event.exactRayIntersection = true;
    candidates.push_back(std::move(event));
}


void addNearMissCandidate(std::vector<SnapCandidate>& candidates, const SnapCandidate& selectedCandidate,
                          const SnapCandidate& otherCandidate, int priority) {
    SnapCandidate event = selectedCandidate;
    if (selectedCandidate.result.directionSnap.kind != DirectionSnapTypes::None) {
        event.result.directionSnap = selectedCandidate.result.directionSnap;
    } else if (otherCandidate.result.directionSnap.kind != DirectionSnapTypes::None) {
        event.result.directionSnap = otherCandidate.result.directionSnap;
    }
    if (!otherCandidate.participatingRays.empty() && event.participatingRays.size() < 2) {
        event.participatingRays.push_back(otherCandidate.participatingRays.front());
    }
    event.priority = priority;
    candidates.push_back(std::move(event));
}
} // namespace

void resolveRayEvents(std::vector<SnapCandidate>& candidates, const SnapRequest& request, const app::SketchProjection& camera,
                      const SnapPolicy& policy) {
    std::optional<std::size_t> selectedIndex;
    for (std::size_t index = 0; index < candidates.size(); ++index) {
        if (!isRayCandidate(candidates[index])) {
            continue;
        }

        if (!selectedIndex || candidates[index].priority > candidates[*selectedIndex].priority ||
            (candidates[index].priority == candidates[*selectedIndex].priority &&
             (candidates[index].sourcePriority > candidates[*selectedIndex].sourcePriority ||
              (candidates[index].sourcePriority == candidates[*selectedIndex].sourcePriority &&
               candidates[index].distancePixels < candidates[*selectedIndex].distancePixels)))) {
            selectedIndex = index;
        }
    }

    if (!selectedIndex) {
        return;
    }

    const std::vector<SnapCandidate> allCandidates = candidates;
    const SnapCandidate selectedCandidate = candidates[*selectedIndex];
    if (selectedCandidate.distancePixels > policy.tolerances.circleSquareCapturePixels) {
        return;
    }

    std::vector<SnapCandidate> rayEvents;
    for (std::size_t firstIndex = 0; firstIndex < allCandidates.size(); ++firstIndex) {
        const auto& firstCandidate = allCandidates[firstIndex];
        if (!isRayCandidate(firstCandidate) || firstCandidate.distancePixels > policy.tolerances.circleSquareCapturePixels) {
            continue;
        }

        const auto& firstRaySnap = firstCandidate.participatingRays.front();
        const auto& firstRay = firstRaySnap.ray;
        for (std::size_t secondIndex = firstIndex + 1; secondIndex < allCandidates.size(); ++secondIndex) {
            const auto& secondCandidate = allCandidates[secondIndex];
            if (!isRayCandidate(secondCandidate) || secondCandidate.distancePixels > policy.tolerances.circleSquareCapturePixels) {
                continue;
            }

            const auto& secondRaySnap = secondCandidate.participatingRays.front();
            const auto& secondRay = secondRaySnap.ray;
            if (geometry::math::distance(firstRay.start, secondRay.start) <=
                policy.tolerances.worldGeometryEpsilon) {
                continue;
            }
            const geometry::Vec2 firstDirection =
                geometry::math::subtract(firstRay.end, firstRay.start);
            const geometry::Vec2 secondDirection =
                geometry::math::subtract(secondRay.end, secondRay.start);
            const double directionScale =
                geometry::math::length(firstDirection) * geometry::math::length(secondDirection);
            const bool parallel =
                directionScale > policy.tolerances.geometryMatchEpsilon &&
                std::abs(geometry::math::cross(firstDirection, secondDirection)) <=
                policy.tolerances.directionVectorEpsilon * directionScale;
            if (parallel) {
                const auto offset = geometry::primitives::projectPointToLine(secondRay.start, firstRay);
                if (offset && geometry::math::distance(offset->point, secondRay.start) <= policy.tolerances.geometryMatchEpsilon) {
                    continue;
                }
            }

            const auto intersection = geometry::intersections::intersectRays(
                firstRay, secondRay, policy.tolerances.rayParameterEpsilon,
                policy.tolerances.directionVectorEpsilon);
            if (intersection) {
                addRayEvent(
                    rayEvents, request, camera, firstCandidate, firstRay, intersection->point,
                    secondCandidate, &secondRay,
                    std::max(raysSnapPriority(firstRaySnap.type), raysSnapPriority(secondRaySnap.type)), policy);
                continue;
            }

            if (firstIndex == *selectedIndex || secondIndex == *selectedIndex) {
                addNearMissCandidate(
                    rayEvents, firstCandidate, secondCandidate,
                    std::max(raysSnapPriority(firstRaySnap.type), raysSnapPriority(secondRaySnap.type)));
            }
        }
    }

    std::vector<SnapCandidate> filteredCandidates;
    filteredCandidates.reserve(candidates.size() + rayEvents.size());
    for (std::size_t index = 0; index < candidates.size(); ++index) {
        if (!isRayCandidate(candidates[index]) || index == *selectedIndex) {
            filteredCandidates.push_back(candidates[index]);
        }
    }
    filteredCandidates.insert(
        filteredCandidates.end(), rayEvents.begin(), rayEvents.end());
    candidates = std::move(filteredCandidates);
}
} // namespace snap::resolution