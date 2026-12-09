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
#include "geometry/primitives/SegmentAlgorithms.h"
#include "sketch/Sketch.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace snap::resolution
{
    namespace
    {
        constexpr double kEventTolerancePixels = 22.0;
        constexpr double kRayParameterTolerance = 1e-8;
        constexpr double kRayCollinearityTolerance = 1e-7;
        constexpr double kGeometryMatchTolerance = 1e-7;

        bool isRayCandidate(const SnapCandidate& candidate) noexcept
        {
            // Only collectors that originate from active model objects attach this
            // metadata. A DirectionSnap projection alone is not a RaysSnap.
            return !candidate.participatingRays.empty();
        }


        // Intersects a forward guide ray with finite sketch bodies.
        // Lines are finite bodies; circles and arcs are intersected by their supporting line
        // and filtered by the ray's forward direction.
        std::vector<core::sketch::Vec2> intersectRayWithEntity(
            const core::sketch::Line2& ray,
            const core::sketch::SketchEntity& entity)
        {
            std::vector<core::sketch::Vec2> points;

            if (const auto* line = std::get_if<core::sketch::Line2>(&entity.geometry))
            {
                const auto hit = geometry::intersections::intersectLines(ray, *line, false);
                if (hit && hit->u >= -kRayParameterTolerance && hit->u <= 1.0 + kRayParameterTolerance &&
                    geometry::primitives::isPointOnRay(hit->point, ray, kRayParameterTolerance,
                                                       kRayCollinearityTolerance))
                {
                    const auto onSegment = geometry::primitives::projectPointToLine(hit->point, *line);
                    if (onSegment && onSegment->parameter >= -kRayParameterTolerance &&
                        onSegment->parameter <= 1.0 + kRayParameterTolerance &&
                        geometry::math::distance(onSegment->point, hit->point) <= kGeometryMatchTolerance)
                    {
                        points.push_back(hit->point);
                    }
                }
                return points;
            }

            geometry::IntersectionOptions options;
            options.lineAsSegment = false;
            std::visit(
                [&](const auto& geometryValue)
                {
                    using GeometryType = std::decay_t<decltype(geometryValue)>;
                    if constexpr (std::is_same_v<GeometryType, core::sketch::Circle2> ||
                        std::is_same_v<GeometryType, core::sketch::Arc2>)
                    {
                        const auto hits = geometry::intersections::intersect(ray, geometryValue, options);
                        for (const auto& hit : hits)
                        {
                            if (geometry::primitives::isPointOnRay(hit.position, ray, kRayParameterTolerance,
                                                                   kRayCollinearityTolerance))
                            {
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
            const SnapCandidate& otherCandidate,
            const core::sketch::Line2* otherRay,
            int priority)
        {
            const double distancePixels = util::distancePixels(camera, point, request.cursor);
            if (distancePixels > kEventTolerancePixels)
            {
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
            const auto isPublicDirection = [](DirectionSnapTypes kind)
            {
                return kind != DirectionSnapTypes::None;
            };
            event.result.directionSnap = DirectionSnap{};
            if (isPublicDirection(selectedCandidate.result.directionSnap.kind))
            {
                event.result.directionSnap = selectedCandidate.result.directionSnap;
            }
            else if (isPublicDirection(otherCandidate.result.directionSnap.kind))
            {
                event.result.directionSnap = otherCandidate.result.directionSnap;
            }

            if (!selectedCandidate.participatingRays.empty())
            {
                auto selectedRaySnap = selectedCandidate.participatingRays.front();
                selectedRaySnap.ray.end = point;
                event.participatingRays.push_back(selectedRaySnap);
            }
            if (otherRay != nullptr && !otherCandidate.participatingRays.empty())
            {
                auto otherRaySnap = otherCandidate.participatingRays.front();
                otherRaySnap.ray.end = point;
                event.participatingRays.push_back(otherRaySnap);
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
        const render::Camera2D& camera)
    {
        if ((request.primitive == PrimitiveType::Circle || request.primitive == PrimitiveType::Arc) &&
            request.drawState == DrawState::Body)
        {
            return;
        }

        std::optional<std::size_t> selectedIndex;
        for (std::size_t index = 0; index < candidates.size(); ++index)
        {
            if (!isRayCandidate(candidates[index]))
            {
                continue;
            }

            const auto rayRank = [&](const SnapCandidate& candidate)
            {
                if (request.primitive == PrimitiveType::Line && request.drawState == DrawState::End &&
                    !candidate.participatingRays.empty() &&
                    candidate.participatingRays.front().type == TypeRays::TangentRay)
                {
                    return 2;
                }
                return 1;
            };
            if (!selectedIndex ||
                rayRank(candidates[index]) > rayRank(candidates[*selectedIndex]) ||
                (rayRank(candidates[index]) == rayRank(candidates[*selectedIndex]) &&
                    (candidates[index].priority > candidates[*selectedIndex].priority ||
                        (candidates[index].priority == candidates[*selectedIndex].priority &&
                            candidates[index].distancePixels < candidates[*selectedIndex].distancePixels))))
            {
                selectedIndex = index;
            }
        }

        if (!selectedIndex)
        {
            return;
        }

        const std::vector<SnapCandidate> allCandidates = candidates;
        const SnapCandidate selectedCandidate = candidates[*selectedIndex];
        const core::sketch::Line2 selectedRay = selectedCandidate.participatingRays.front().ray;
        if (selectedCandidate.distancePixels > kEventTolerancePixels)
        {
            return;
        }

        // Keep only the nearest guide projection while preserving independent model point snaps.
        std::vector<SnapCandidate> filteredCandidates;
        filteredCandidates.reserve(candidates.size());
        for (std::size_t index = 0; index < candidates.size(); ++index)
        {
            if (isRayCandidate(candidates[index]))
            {
                if (index == *selectedIndex)
                {
                    filteredCandidates.push_back(candidates[index]);
                }
            }
            else
            {
                filteredCandidates.push_back(candidates[index]);
            }
        }
        candidates = std::move(filteredCandidates);

        // Ray-to-ray events are initiated only by the selected guide.
        for (const auto& otherCandidate : allCandidates)
        {
            if (!isRayCandidate(otherCandidate))
            {
                continue;
            }

            const auto& otherRaySnap = otherCandidate.participatingRays.front();
            if (request.primitive == PrimitiveType::Line && request.drawState == DrawState::End &&
                !selectedCandidate.participatingRays.empty() &&
                selectedCandidate.participatingRays.front().type == TypeRays::TangentRay &&
                otherRaySnap.type != TypeRays::TangentRay)
            {
                continue;
            }
            const auto& otherRay = otherRaySnap.ray;
            const double originDistance = geometry::math::distance(selectedRay.start, otherRay.start);
            if (originDistance <= 1e-8)
            {
                continue;
            }
            if (otherRay.start == selectedRay.start && otherRay.end == selectedRay.end)
            {
                continue;
            }

            const geometry::Vec2 selectedDirection = geometry::math::subtract(selectedRay.end, selectedRay.start);
            const geometry::Vec2 otherDirection = geometry::math::subtract(otherRay.end, otherRay.start);
            const double directionScale = geometry::math::length(selectedDirection) *
                geometry::math::length(otherDirection);
            const bool parallel = directionScale > kGeometryMatchTolerance &&
                std::abs(geometry::math::cross(selectedDirection, otherDirection)) <= 1e-12 * directionScale;
            if (parallel)
            {
                const auto offset = geometry::primitives::projectPointToLine(otherRay.start, selectedRay);
                if (offset && geometry::math::distance(offset->point, otherRay.start) <= kGeometryMatchTolerance)
                {
                    continue;
                }
            }

            const auto intersection = geometry::intersections::intersectRays(
                selectedRay, otherRay, kRayParameterTolerance, 1e-12);
            if (intersection)
            {
                addRayEvent(
                    candidates,
                    request,
                    camera,
                    selectedCandidate,
                    selectedRay,
                    intersection->point,
                    otherCandidate,
                    &otherRay,
                    135);
                continue;
            }

            // A near miss is not a geometric intersection. Never average two
            // projections: that would bend both immutable guide rays.
            continue;
        }

        // Ray-to-body events create exact model intersections, not body projections.
        const auto allPointElementsResult = sketch.pointElements(core::sketch::PointElementScope::All);
        if (!allPointElementsResult)
        {
            return;
        }
        const auto& allPointElements = allPointElementsResult.value();
        const auto entities = sketch.entities();
        if (!entities)
        {
            return;
        }

        for (const auto& entity : entities.value())
        {
            const core::sketch::GeometryRef entityRef{
                entity.id,
                core::sketch::SubElement::Whole
            };
            if (util::isForbidden(entityRef, request.forbiddenObjects))
            {
                continue;
            }

            for (const auto point : intersectRayWithEntity(selectedRay, entity))
            {
                bool hasEntityPointElementAtIntersection = false;

                for (const auto& pointElement : allPointElements)
                {
                    if (geometry::math::distance(pointElement.position, point) > kGeometryMatchTolerance)
                    {
                        continue;
                    }

                    if (util::isForbidden(pointElement.ref, request.forbiddenObjects))
                    {
                        continue;
                    }
                    if (pointElement.ref.entity == entity.id)
                    {
                        hasEntityPointElementAtIntersection = true;
                    }

                    SnapResult coincident;
                    util::setSnapObjects(coincident.pointSnap, PointSnapTypes::Coincident, pointElement.ref);
                    addRayEvent(
                        candidates,
                        request,
                        camera,
                        selectedCandidate,
                        selectedRay,
                        point,
                        SnapCandidate{coincident, 0.0, 0, {}},
                        nullptr,
                        140);
                }

                if (!hasEntityPointElementAtIntersection)
                {
                    SnapResult coincident;
                    util::setSnapObjects(coincident.pointSnap, PointSnapTypes::Coincident, entityRef);
                    addRayEvent(
                        candidates,
                        request,
                        camera,
                        selectedCandidate,
                        selectedRay,
                        point,
                        SnapCandidate{coincident, 0.0, 0, {}},
                        nullptr,
                        140);
                }
            }
        }
    }
} // namespace snap::resolution
