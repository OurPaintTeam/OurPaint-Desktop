#include "CameraMetrics.h"
#include "DirectionProjection.h"
#include "GeometryQueries.h"
#include "GeometryRefUtils.h"
#include "SketchGeometryProvider.h"
#include "SnapObjectUtils.h"
#include "geometry/primitives/VectorMath.h"
#include "geometry/relations/PointCurveTangency.h"

#include <algorithm>
#include <cmath>
#include <variant>

namespace snap::collectors::tangent
{
    namespace
    {
        constexpr double kRayTolerancePixels = 12.0;
        constexpr double kEpsilon = 1e-12;
        constexpr double kWorldEpsilon = 1e-8;

        struct SupportingCircle
        {
            geometry::Vec2 center;
            double radius = 0.0;
        };

        std::optional<SupportingCircle> supportingCircle(const core::sketch::SketchGeometry& geometry)
        {
            if (const auto* circle = std::get_if<core::sketch::Circle2>(&geometry))
            {
                if (!geometry::math::isFinite(*circle) || circle->radius <= geometry::math::epsilon)
                {
                    return std::nullopt;
                }
                return SupportingCircle{circle->center, circle->radius};
            }
            if (const auto* arc = std::get_if<core::sketch::Arc2>(&geometry))
            {
                const auto radius = geometry::primitives::arcRadius(*arc);
                if (!radius)
                {
                    return std::nullopt;
                }
                return SupportingCircle{arc->center, *radius};
            }
            return std::nullopt;
        }

        void appendRayCandidate(
            std::vector<SnapCandidate>& candidates,
            const SnapRequest& request,
            const render::Camera2D& camera,
            geometry::Vec2 origin,
            geometry::Vec2 direction,
            DirectionSnapTypes kind,
            core::sketch::GeometryRef ref,
            int priority)
        {
            auto projection = util::projectCursorToDirection(
                request.cursor, origin, direction, true, camera);
            if (!projection || projection->distancePixels > kRayTolerancePixels)
            {
                return;
            }

            SnapCandidate candidate;
            candidate.result.empty = false;
            candidate.result.point = util::toPoint(projection->point);
            const auto guide = util::toLine(origin, projection->point);
            const TypeRays rayType = kind == DirectionSnapTypes::Tangent
                                         ? TypeRays::TangentRay
                                         : TypeRays::CircleCenterRay;
            candidate.participatingRays.push_back(RaySnap{rayType, ref, guide});
            util::setSnapObjects(candidate.result.directionSnap, kind, ref);
            candidate.distancePixels = projection->distancePixels;
            candidate.priority = priority;
            candidates.push_back(std::move(candidate));
        }

        void appendBothRayDirections(
            std::vector<SnapCandidate>& candidates,
            const SnapRequest& request,
            const render::Camera2D& camera,
            geometry::Vec2 origin,
            geometry::Vec2 direction,
            DirectionSnapTypes kind,
            core::sketch::GeometryRef ref,
            int priority)
        {
            appendRayCandidate(candidates, request, camera, origin, direction, kind, ref, priority);
            appendRayCandidate(candidates, request, camera, origin,
                               geometry::math::multiply(direction, -1.0), kind, ref, priority);
        }

        void appendCircleTangentRays(
            std::vector<SnapCandidate>& candidates,
            const SnapRequest& request,
            const render::Camera2D& camera,
            const SupportingCircle& circle,
            core::sketch::GeometryRef ref)
        {
            if (request.anchors.empty() || circle.radius < 0.0)
            {
                return;
            }

            const geometry::Vec2 origin = util::toVec(request.anchors.front().position);
            const geometry::Vec2 fromCenter = geometry::math::subtract(origin, circle.center);
            const double distanceSquared = geometry::math::lengthSquared(fromCenter);
            const double radiusSquared = circle.radius * circle.radius;
            if (distanceSquared <= kEpsilon)
            {
                return;
            }

            const geometry::Vec2 centerDirection = geometry::math::subtract(circle.center, origin);
            appendBothRayDirections(candidates, request, camera, origin, centerDirection,
                                    DirectionSnapTypes::None, ref, 48);

            if (distanceSquared < radiusSquared - kWorldEpsilon)
            {
                return;
            }

            if (std::abs(distanceSquared - radiusSquared) <= kWorldEpsilon)
            {
                const geometry::Vec2 tangentDirection{-fromCenter.y, fromCenter.x};
                appendBothRayDirections(candidates, request, camera, origin, tangentDirection,
                                        DirectionSnapTypes::Tangent, ref, 1000);
                return;
            }

            // Line End uses the complete supporting circle, including the invisible
            // portion of an active arc, when constructing tangent directions.
            const auto tangentPoints = geometry::relations::pointTangenciesToCircle(
                origin, request.cursor, circle.center, circle.radius);

            for (const auto& tangentPoint : tangentPoints)
            {
                appendBothRayDirections(
                    candidates,
                    request,
                    camera,
                    origin,
                    geometry::math::subtract(tangentPoint.point, origin),
                    DirectionSnapTypes::Tangent,
                    ref,
                    1000);
            }
        }
    }

    std::vector<SnapCandidate> collect(
        const SnapRequest& request,
        const core::sketch::Sketch& sketch,
        const render::Camera2D& camera)
    {
        std::vector<SnapCandidate> candidates;
        const bool lineEnd = request.primitive == PrimitiveType::Line && request.drawState == DrawState::End &&
            !request.anchors.empty();
        // Tangent/through-center rays from active circles and arcs are a Line End
        // interaction only. Do not expose this ray family for Point, Line Start,
        // Circle Center, or Arc Center/Start/End.
        if (!lineEnd)
        {
            return candidates;
        }

        // Tangent and through-center ray sources are active circles/arcs only.
        std::vector<std::pair<core::sketch::GeometryRef, core::sketch::SketchGeometry>> sources;
        for (const auto& ref : request.activeObjects)
        {
            if (util::isForbidden(ref, request.forbiddenObjects))
            {
                continue;
            }
            auto geometry = util::geometryOf(sketch, ref);
            if (geometry && supportingCircle(*geometry))
            {
                sources.emplace_back(ref, *geometry);
            }
        }

        for (const auto& [ref, geometryValue] : sources)
        {
            const auto circle = supportingCircle(geometryValue);
            if (!circle)
            {
                continue;
            }
            appendCircleTangentRays(candidates, request, camera, *circle, ref);
        }
        const auto entities = sketch.entities();
        if (!entities)
        {
            return candidates;
        }

        // A tangent ray may be anchored by coincidence with any other object.
        // In that case the coincidence point, not the free ray projection, is
        // the cursor anchor; both relations are retained in the result.
        const std::size_t tangentCount = candidates.size();
        std::vector<SnapCandidate> tangentCoincidences;
        for (std::size_t i = 0; i < tangentCount; ++i)
        {
            const auto& tangent = candidates[i];
            if (tangent.participatingRays.empty() || tangent.result.directionSnap.kind != DirectionSnapTypes::Tangent)
            {
                continue;
            }
            const geometry::Vec2 origin = tangent.participatingRays.front().ray.start;
            const geometry::Vec2 direction =
                geometry::math::subtract(tangent.participatingRays.front().ray.end, origin);
            const double len2 = geometry::math::lengthSquared(direction);
            if (len2 <= kEpsilon)
            {
                continue;
            }
            for (const auto& entity : entities.value())
            {
                const core::sketch::GeometryRef target{entity.id, core::sketch::SubElement::Whole};
                if (util::isForbidden(target, request.forbiddenObjects))
                {
                    continue;
                }
                const auto point = util::closestPointOnGeometry(request.cursor, entity.geometry);
                if (!point || util::distancePixels(camera, request.cursor, *point) > kRayTolerancePixels)
                {
                    continue;
                }
                const geometry::Vec2 delta = geometry::math::subtract(*point, origin);
                const double t = geometry::math::dot(delta, direction) / len2;
                if (t < -kWorldEpsilon)
                {
                    continue;
                }
                const geometry::Vec2 projected = geometry::math::add(origin, geometry::math::multiply(direction, t));
                if (util::distancePixels(camera, *point, projected) > kRayTolerancePixels)
                {
                    continue;
                }
                SnapCandidate combined;
                combined.result.empty = false;
                combined.result.point = util::toPoint(*point);
                combined.result.directionSnap = tangent.result.directionSnap;
                combined.participatingRays = tangent.participatingRays;
                util::setSnapObjects(combined.result.pointSnap, PointSnapTypes::Coincident, target);
                combined.distancePixels = util::distancePixels(camera, request.cursor, *point);
                combined.priority = tangent.priority + 20;
                tangentCoincidences.push_back(std::move(combined));
            }
        }
        // Preserve special point semantics when the tangent ray passes through an
        // existing endpoint/center or a line midpoint. This creates one shared
        // anchor carrying Tangent + Coincident/Midpoint rather than a free tangent
        // projection competing with the point snap.
        for (std::size_t i = 0; i < tangentCount; ++i)
        {
            const auto& tangent = candidates[i];
            if (tangent.participatingRays.empty() || tangent.result.directionSnap.kind != DirectionSnapTypes::Tangent)
            {
                continue;
            }
            const geometry::Vec2 origin = tangent.participatingRays.front().ray.start;
            const geometry::Vec2 direction =
                geometry::math::subtract(tangent.participatingRays.front().ray.end, origin);
            const double len2 = geometry::math::lengthSquared(direction);
            if (len2 <= kEpsilon)
            {
                continue;
            }

            auto appendPointEvent = [&](geometry::Vec2 point, core::sketch::GeometryRef target,
                                        PointSnapTypes pointKind, int priority)
            {
                if (util::distancePixels(camera, request.cursor, point) > kRayTolerancePixels)
                {
                    return;
                }
                const geometry::Vec2 delta = geometry::math::subtract(point, origin);
                const double t = geometry::math::dot(delta, direction) / len2;
                if (t < -kWorldEpsilon)
                {
                    return;
                }
                const geometry::Vec2 projected = geometry::math::add(origin, geometry::math::multiply(direction, t));
                if (util::distancePixels(camera, point, projected) > kRayTolerancePixels)
                {
                    return;
                }
                SnapCandidate combined;
                combined.result.empty = false;
                combined.result.point = util::toPoint(point);
                combined.result.directionSnap = tangent.result.directionSnap;
                combined.participatingRays = tangent.participatingRays;
                util::setSnapObjects(combined.result.pointSnap, pointKind, target);
                combined.distancePixels = util::distancePixels(camera, request.cursor, point);
                combined.priority = priority;
                tangentCoincidences.push_back(std::move(combined));
            };

            for (const auto& element : util::pointElements(sketch, request.forbiddenObjects))
            {
                appendPointEvent(element.position, element.ref, PointSnapTypes::Coincident, tangent.priority + 25);
            }

            for (const auto& entity : entities.value())
            {
                const auto midpoint = util::midpointOf(entity);
                if (midpoint)
                {
                    const core::sketch::GeometryRef target{entity.id, core::sketch::SubElement::Whole};
                    if (!util::isForbidden(target, request.forbiddenObjects))
                    {
                        appendPointEvent(*midpoint, target, PointSnapTypes::Midpoint, tangent.priority + 30);
                    }
                }
            }
        }

        candidates.insert(candidates.end(), tangentCoincidences.begin(), tangentCoincidences.end());
        return candidates;
    }
}
