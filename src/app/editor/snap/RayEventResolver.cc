#include "RayEventResolver.h"

#include "algorithms/CameraMetrics.h"
#include "algorithms/GeometryRefUtils.h"
#include "algorithms/SketchGeometryProvider.h"
#include "algorithms/SnapObjectUtils.h"
#include "geometry/primitives/VectorMath.h"
#include "Camera2D.h"
#include "geometry/intersections/IntersectionDispatcher.h"
#include "geometry/intersections/LineLineIntersection.h"
#include "geometry/intersections/RayRayIntersection.h"
#include "geometry/primitives/RayAlgorithms.h"
#include "sketch/Sketch.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace snap::resolution {
namespace {

constexpr double kEventTolerancePixels = 18.0;
constexpr double kRayParameterTolerance = 1e-8;
constexpr double kRayCollinearityTolerance = 1e-7;
constexpr double kGeometryMatchTolerance = 1e-7;

bool isDirectionKind(SnapKind kind) noexcept {
    return kind == SnapKind::Horizontal ||
           kind == SnapKind::Vertical ||
           kind == SnapKind::Parallel ||
           kind == SnapKind::Perpendicular;
}

bool isAlignmentKind(SnapKind kind) noexcept {
    return kind == SnapKind::Alignment || kind == SnapKind::AlignmentCoincident;
}

bool isRayKind(SnapKind kind) noexcept {
    return isDirectionKind(kind) || isAlignmentKind(kind);
}

bool isRayCandidate(const SnapCandidate& candidate) noexcept {
    return !candidate.result.guides.empty() &&
           isRayKind(candidate.result.firstSnap.kind);
}

// Intersects a forward guide ray with finite sketch bodies.
// Lines are finite bodies; circles and arcs are intersected by their supporting line
// and filtered by the ray's forward direction.
std::vector<core::sketch::Vec2> intersectRayWithEntity(
    const core::sketch::Line2& ray,
    const core::sketch::SketchEntity& entity) {
    std::vector<core::sketch::Vec2> points;

    if (const auto* line = std::get_if<core::sketch::Line2>(&entity.geometry)) {
        const auto hit = geometry::intersections::intersectLines(ray, *line, false);
        if (hit &&
            hit->u >= -kRayParameterTolerance &&
            hit->u <= 1.0 + kRayParameterTolerance &&
            geometry::primitives::isPointOnRay(hit->point, ray, kRayParameterTolerance, kRayCollinearityTolerance)) {
            points.push_back(hit->point);
        }
        return points;
    }

    geometry::IntersectionOptions options;
    options.lineAsSegment = false;
    std::visit(
        [&](const auto& geometryValue) {
            using GeometryType = std::decay_t<decltype(geometryValue)>;
            if constexpr (std::is_same_v<GeometryType, core::sketch::Circle2> ||
                          std::is_same_v<GeometryType, core::sketch::Arc2>) {
                const auto hits = geometry::intersections::intersect(ray, geometryValue, options);
                for (const auto& hit : hits) {
                    if (geometry::primitives::isPointOnRay(hit.position, ray, kRayParameterTolerance, kRayCollinearityTolerance)) {
                        points.push_back(hit.position);
                    }
                }
            }
        },
        entity.geometry);

    return points;
}

void addRayEvent(
    std::vector<SnapCandidate>& candidates,
    const SnapRequest& request,
    const render::Camera2D& camera,
    const SnapCandidate& selectedCandidate,
    const core::sketch::Line2& selectedRay,
    core::sketch::Vec2 point,
    const SnapResult& otherConditions,
    const core::sketch::Line2* otherRay,
    int priority) {
    const double distancePixels = util::distancePixels(camera, point, request.cursor);
    if (distancePixels > kEventTolerancePixels) {
        return;
    }

    SnapCandidate event;
    event.result.empty = false;
    event.result.point = core::sketch::Point2{point};
    event.result.appendSnap(selectedCandidate.result.firstSnap);
    event.result.appendSnap(selectedCandidate.result.secondSnap);
    for (const auto& snap : selectedCandidate.result.additionalSnaps) {
        event.result.appendSnap(snap);
    }
    event.result.appendSnap(otherConditions.firstSnap);
    event.result.appendSnap(otherConditions.secondSnap);
    for (const auto& snap : otherConditions.additionalSnaps) {
        event.result.appendSnap(snap);
    }
    event.result.guides.push_back(util::toLine(selectedRay.start, point));
    if (otherRay != nullptr) {
        event.result.guides.push_back(util::toLine(otherRay->start, point));
    }
    event.distancePixels = distancePixels;
    event.priority = priority;
    candidates.push_back(std::move(event));
}

} // namespace

void resolveRayEvents(
    std::vector<SnapCandidate>& candidates,
    const SnapRequest& request,
    const core::sketch::Sketch& sketch,
    const render::Camera2D& camera) {
    std::optional<std::size_t> selectedIndex;
    for (std::size_t index = 0; index < candidates.size(); ++index) {
        if (!isRayCandidate(candidates[index])) {
            continue;
        }

        if (!selectedIndex ||
            candidates[index].distancePixels < candidates[*selectedIndex].distancePixels ||
            (candidates[index].distancePixels == candidates[*selectedIndex].distancePixels &&
             candidates[index].priority > candidates[*selectedIndex].priority)) {
            selectedIndex = index;
        }
    }

    if (!selectedIndex) {
        return;
    }

    const std::vector<SnapCandidate> allCandidates = candidates;
    const SnapCandidate selectedCandidate = candidates[*selectedIndex];
    const core::sketch::Line2 selectedRay = selectedCandidate.result.guides.front();
    if (selectedCandidate.distancePixels > kEventTolerancePixels) {
        return;
    }

    // Keep only the nearest guide projection while preserving independent model point snaps.
    std::vector<SnapCandidate> filteredCandidates;
    filteredCandidates.reserve(candidates.size());
    for (std::size_t index = 0; index < candidates.size(); ++index) {
        if (isRayCandidate(candidates[index])) {
            if (index == *selectedIndex) {
                filteredCandidates.push_back(candidates[index]);
            }
        } else {
            filteredCandidates.push_back(candidates[index]);
        }
    }
    candidates = std::move(filteredCandidates);

    // Ray-to-ray events are initiated only by the selected guide.
    for (const auto& otherCandidate : allCandidates) {
        if (!isRayCandidate(otherCandidate)) {
            continue;
        }

        const auto& otherRay = otherCandidate.result.guides.front();
        const double originDistance = geometry::math::distance(selectedRay.start, otherRay.start);
        if (originDistance <= 1e-8) {
            continue;
        }
        if (otherRay.start == selectedRay.start && otherRay.end == selectedRay.end) {
            continue;
        }

        const auto intersection = geometry::intersections::intersectRays(
            selectedRay, otherRay, kRayParameterTolerance, 1e-12);
        if (intersection) {
            addRayEvent(
                candidates,
                request,
                camera,
                selectedCandidate,
                selectedRay,
                intersection->point,
                otherCandidate.result,
                &otherRay,
                135);
        }
    }

    // Ray-to-body events create exact model intersections, not body projections.
    const auto allPointElementsResult = sketch.pointElements(core::sketch::PointElementScope::All);
    if (!allPointElementsResult) {
        return;
    }
    const auto& allPointElements = allPointElementsResult.value();
    const auto entities = sketch.entities();
    if (!entities) {
        return;
    }

    for (const auto& entity : entities.value()) {
        const core::sketch::GeometryRef entityRef{
            entity.id,
            core::sketch::SubElement::Whole};
        if (util::isForbidden(entityRef, request.forbiddenObjects)) {
            continue;
        }

        for (const auto point : intersectRayWithEntity(selectedRay, entity)) {
            bool hasEntityPointElementAtIntersection = false;

            for (const auto& pointElement : allPointElements) {
                if (geometry::math::distance(pointElement.position, point) > kGeometryMatchTolerance) {
                    continue;
                }

                if (pointElement.ref.entity == entity.id) {
                    hasEntityPointElementAtIntersection = true;
                }
                if (util::isForbidden(pointElement.ref, request.forbiddenObjects)) {
                    continue;
                }

                SnapResult coincident;
                util::setSnapObjects(coincident.firstSnap, SnapKind::Coincident, pointElement.ref);
                addRayEvent(
                    candidates,
                    request,
                    camera,
                    selectedCandidate,
                    selectedRay,
                    point,
                    coincident,
                    nullptr,
                    140);
            }

            if (!hasEntityPointElementAtIntersection) {
                SnapResult coincident;
                util::setSnapObjects(coincident.firstSnap, SnapKind::Coincident, entityRef);
                addRayEvent(
                    candidates,
                    request,
                    camera,
                    selectedCandidate,
                    selectedRay,
                    point,
                    coincident,
                    nullptr,
                    140);
            }
        }
    }
}

} // namespace snap::resolution
