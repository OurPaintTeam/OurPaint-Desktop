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
#include "geometry/primitives/ArcAlgorithms.h"

#include <vector>
#include <algorithm>

#include "GeometryRefUtils.h"
#include "SketchGeometryProvider.h"
#include "algorithms/SnapObjectUtils.h"

#include "SnapRequest.h"
#include "SnapPolicy.h"

namespace snap
{
    SnapSystem::SnapSystem(const core::sketch::Sketch& sketch, const render::Camera2D& camera)
        : sketch_(sketch), camera_(camera)
    {
    }

    std::optional<SnapResult> SnapSystem::getSnapCandidates(const SnapRequest& request) const
    {
        auto candidate = parseRequest(request);
        if (!candidate)
        {
            return std::nullopt;
        }
        return candidate->result;
    }

    std::optional<SnapCandidate> SnapSystem::parseRequest(const SnapRequest& request) const
    {
        if (request.action != ActionType::Draw)
        {
            return std::nullopt;
        }
        return snapForDrawing(request);
    }

    std::optional<SnapCandidate> SnapSystem::snapForDrawing(const SnapRequest& request) const
    {
        if (request.activeObjects.size() > 2)
        {
            return std::nullopt;
        }
        const SnapPolicy policy = snapPolicyFor(request.primitive, request.drawState);
        if (policy.empty())
        {
            return std::nullopt;
        }

        std::vector<SnapCandidate> candidates;
        auto append = [&](std::vector<SnapCandidate> found)
        {
            candidates.insert(candidates.end(), found.begin(), found.end());
        };
        if (policy.allows(PointSnapTypes::Coincident))
        {
            append(collectors::coincident::collect(request, sketch_, camera_));
        }
        if (policy.allows(PointSnapTypes::Midpoint))
        {
            append(collectors::midpoint::collect(request, sketch_, camera_));
        }
        if (policy.allows(PointSnapTypes::Intersection))
        {
            append(collectors::intersection::collect(request, sketch_, camera_));
        }
        if (policy.allows(TypeRays::HorizontalRay) ||
            policy.allows(TypeRays::VerticalRay) ||
            policy.allows(TypeRays::PerpendicularRay) ||
            policy.allows(TypeRays::ContinuationRay))
        {
            append(collectors::alignment::collect(request, sketch_, camera_));
        }
        if (!policy.directionTypes.empty())
        {
            append(collectors::direction::collect(request, sketch_, camera_));
        }
        if (policy.allows(TypeRays::TangentRay) ||
            policy.allows(TypeRays::CircleCenterRay))
        {
            append(collectors::tangent::collect(request, sketch_, camera_));
        }
        resolution::resolveRayEvents(candidates, request, sketch_, camera_);
        auto selected = resolution::selectCandidate(std::move(candidates), camera_);
        if (!selected)
        {
            return std::nullopt;
        }

        // The collectors attach ray metadata only for eligible active sources.
        // Preserve up to two independently participating rays in the public result.
        if (!selected->participatingRays.empty())
        {
            selected->result.raysSnap.firstRaySnap = selected->participatingRays[0];
        }
        if (selected->participatingRays.size() > 1)
        {
            selected->result.raysSnap.secondRaySnap = selected->participatingRays[1];
        }
        auto appendDisplayedRay = [&](RaySnap& raySnap)
        {
            if (raySnap.type == TypeRays::None || request.anchors.empty() ||
                request.primitive != PrimitiveType::Line || request.drawState != DrawState::End)
            {
                return;
            }

            const geometry::Vec2 anchor = util::toVec(request.anchors.front().position);
            const auto source = util::geometryOf(sketch_, raySnap.sourceObject);
            if (!source)
            {
                return;
            }

            std::optional<geometry::Vec2> circleCenter;
            std::optional<double> circleRadius;
            if (const auto* circle = std::get_if<core::sketch::Circle2>(&*source))
            {
                circleCenter = circle->center;
                circleRadius = std::abs(circle->radius);
            }
            else if (const auto* arc = std::get_if<core::sketch::Arc2>(&*source))
            {
                circleCenter = arc->center;
                circleRadius = geometry::primitives::arcRadius(*arc);
            }
            if (!circleCenter || !circleRadius || *circleRadius <= geometry::math::epsilon)
            {
                return;
            }

            // Keep the geometrically defined ray fixed. The cursor may shorten the
            // visible segment, but it must never become an endpoint off that ray.
            // The full segment is always anchor -> predicted circle intersection.
            const auto clipTowardCirclePoint = [&](const geometry::Vec2& circlePoint)
            {
                const core::sketch::Line2 fullRay{anchor, circlePoint};
                const auto projection = geometry::primitives::projectPointToLine(request.cursor, fullRay);
                if (!projection)
                {
                    raySnap.ray = fullRay;
                    return;
                }

                const bool projectionOnSegment = projection->parameter >= 0.0 &&
                    projection->parameter <= 1.0;
                const bool cursorCloserToCirclePoint =
                    geometry::math::distance(request.cursor, circlePoint) <
                    geometry::math::distance(anchor, circlePoint);
                if (projectionOnSegment && cursorCloserToCirclePoint)
                {
                    raySnap.ray = core::sketch::Line2{projection->point, circlePoint};
                }
                else
                {
                    raySnap.ray = fullRay;
                }
            };

            if (raySnap.type == TypeRays::TangentRay)
            {
                // The perpendicular foot from the center onto the fixed tangent
                // direction is the predicted point of tangency.
                const auto tangent = geometry::primitives::projectPointToLine(*circleCenter, raySnap.ray);
                if (!tangent || std::abs(geometry::math::distance(tangent->point, *circleCenter) -
                    *circleRadius) > 1e-6)
                    return;

                // If the line's first anchor already lies on the circle, that
                // anchor is the tangent point. Clipping anchor -> tangent point
                // would collapse the visible tangent to a zero-length segment.
                // Keep the cursor projection on the same immutable tangent line.
                if (geometry::math::distance(anchor, tangent->point) <= 1e-8)
                {
                    const auto cursorProjection = geometry::primitives::projectPointToLine(request.cursor, raySnap.ray);
                    if (cursorProjection && cursorProjection->parameter >= -1e-8)
                    {
                        raySnap.ray = core::sketch::Line2{anchor, cursorProjection->point};
                    }
                    return;
                }

                clipTowardCirclePoint(tangent->point);
                return;
            }

            if (raySnap.type == TypeRays::CircleCenterRay)
            {
                const geometry::Vec2 towardCenter = geometry::math::subtract(*circleCenter, anchor);
                const double length = geometry::math::length(towardCenter);
                if (length <= geometry::math::epsilon)
                {
                    return;
                }
                const geometry::Vec2 opposite = geometry::math::add(
                    *circleCenter, geometry::math::multiply(towardCenter, *circleRadius / length));
                clipTowardCirclePoint(opposite);
                return;
            }

            // Preserve the established clipping behavior for other line-end rays.
            if (geometry::math::distance(anchor, raySnap.ray.start) > 1e-8 &&
                geometry::primitives::isPointOnRay(anchor, raySnap.ray, 1e-8, 1e-7))
            {
                const core::sketch::Line2 newSegment{anchor, selected->result.point.position};
                const auto hit = geometry::intersections::intersectLines(raySnap.ray, newSegment, false);
                if (hit && hit->u >= -1e-8 && hit->u <= 1.0 + 1e-8)
                {
                    const auto onNewSegment = geometry::primitives::projectPointToLine(hit->point, newSegment);
                    if (onNewSegment && onNewSegment->parameter >= -1e-8 &&
                        onNewSegment->parameter <= 1.0 + 1e-8)
                    {
                        raySnap.ray.end = hit->point;
                    }
                }
            }
        };
        appendDisplayedRay(selected->result.raysSnap.firstRaySnap);
        appendDisplayedRay(selected->result.raysSnap.secondRaySnap);
        return selected;
    }
}
