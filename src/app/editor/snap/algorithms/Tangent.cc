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

namespace snap::collectors::tangent {
namespace {
constexpr double kRayTolerancePixels = 12.0;
constexpr double kEpsilon = 1e-12;
constexpr double kWorldEpsilon = 1e-8;

struct SupportingCircle {
    geometry::Vec2 center;
    double radius = 0.0;
};

std::optional<SupportingCircle> supportingCircle(const core::sketch::SketchGeometry& geometry) {
    if (const auto* circle = std::get_if<core::sketch::Circle2>(&geometry)) {
        if (!geometry::math::isFinite(*circle) || circle->radius <= geometry::math::epsilon) {
            return std::nullopt;
        }
        return SupportingCircle{circle->center, circle->radius};
    }
    if (const auto* arc = std::get_if<core::sketch::Arc2>(&geometry)) {
        const auto radius = geometry::primitives::arcRadius(*arc);
        if (!radius) {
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
    SnapKind kind,
    core::sketch::GeometryRef ref,
    int priority) {
    auto projection = util::projectCursorToDirection(
        request.cursor, origin, direction, true, camera);
    if (!projection || projection->distancePixels > kRayTolerancePixels) {
        return;
    }

    SnapCandidate candidate;
    candidate.result.empty = false;
    candidate.result.point = util::toPoint(projection->point);
    const auto guide = util::toLine(origin, projection->point);
    const TypeRays rayType = kind == SnapKind::Tangent ? TypeRays::TangentRay : TypeRays::CircleCenterRay;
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
    SnapKind kind,
    core::sketch::GeometryRef ref,
    int priority) {
    appendRayCandidate(candidates, request, camera, origin, direction, kind, ref, priority);
    appendRayCandidate(candidates, request, camera, origin,
                       geometry::math::multiply(direction, -1.0), kind, ref, priority);
}

void appendCircleTangentRays(
    std::vector<SnapCandidate>& candidates,
    const SnapRequest& request,
    const render::Camera2D& camera,
    const SupportingCircle& circle,
    core::sketch::GeometryRef ref) {
    if (request.anchors.empty() || circle.radius < 0.0) {
        return;
    }

    const geometry::Vec2 origin = util::toVec(request.anchors.front().position);
    const geometry::Vec2 fromCenter = geometry::math::subtract(origin, circle.center);
    const double distanceSquared = geometry::math::lengthSquared(fromCenter);
    const double radiusSquared = circle.radius * circle.radius;
    if (distanceSquared <= kEpsilon) {
        return;
    }

    const geometry::Vec2 centerDirection = geometry::math::subtract(circle.center, origin);
    appendBothRayDirections(candidates, request, camera, origin, centerDirection,
                            SnapKind::AlignmentCoincident, ref, 48);

    if (distanceSquared < radiusSquared - kWorldEpsilon) {
        return;
    }

    if (std::abs(distanceSquared - radiusSquared) <= kWorldEpsilon) {
        const geometry::Vec2 tangentDirection{-fromCenter.y, fromCenter.x};
        appendBothRayDirections(candidates, request, camera, origin, tangentDirection,
                                SnapKind::Tangent, ref, 1000);
        return;
    }

    // Line End uses the complete supporting circle, including the invisible
    // portion of an active arc, when constructing tangent directions.
    const auto tangentPoints = geometry::relations::pointTangenciesToCircle(
        origin, request.cursor, circle.center, circle.radius);

    for (const auto& tangentPoint : tangentPoints) {
        appendBothRayDirections(
            candidates,
            request,
            camera,
            origin,
            geometry::math::subtract(tangentPoint.point, origin),
            SnapKind::Tangent,
            ref,
            1000);
    }
}
}

std::vector<SnapCandidate> collect(
    const SnapRequest& request,
    const core::sketch::Sketch& sketch,
    const render::Camera2D& camera) {
    std::vector<SnapCandidate> candidates;
    const bool curveBody = (request.primitive == PrimitiveType::Circle || request.primitive == PrimitiveType::Arc) &&
                           request.drawState == DrawState::Body;
    const bool lineEnd = request.primitive == PrimitiveType::Line && request.drawState == DrawState::End &&
                         !request.anchors.empty();
    if (!curveBody && !lineEnd) {
        return candidates;
    }

    // Line End tangent rays are sourced only by active circles/arcs. Curve Body
    // tangency is evaluated against every eligible model curve, independent of selection.
    std::vector<std::pair<core::sketch::GeometryRef, core::sketch::SketchGeometry>> sources;
    if (lineEnd) {
        for (const auto& ref : request.activeObjects) {
            if (util::isForbidden(ref, request.forbiddenObjects)) {
                continue;
            }
            auto geometry = util::geometryOf(sketch, ref);
            if (geometry && supportingCircle(*geometry)) {
                sources.emplace_back(ref, *geometry);
            }
        }
    } else {
        const auto entities = sketch.entities();
        if (!entities) {
            return candidates;
        }
        for (const auto& entity : entities.value()) {
            const core::sketch::GeometryRef ref{entity.id, core::sketch::SubElement::Whole};
            if (util::isForbidden(ref, request.forbiddenObjects) || !supportingCircle(entity.geometry)) {
                continue;
            }
            sources.emplace_back(ref, entity.geometry);
        }
    }
    // Circle/Arc Body can also be tangent to an existing finite line segment.
    // The first anchor is the new curve center; the cursor defines its radius.
    // A tangent candidate exists when the perpendicular foot from that center
    // lies on the segment and is within the 12 px capture radius of the cursor.
    if (curveBody && !request.anchors.empty()) {
        const geometry::Vec2 center = util::toVec(request.anchors.front().position);
        const double requestedRadius = geometry::math::distance(center, request.cursor);
        if (std::isfinite(requestedRadius) && requestedRadius > kEpsilon) {
            const auto lineEntities = sketch.entities();
            if (lineEntities) {
                for (const auto& entity : lineEntities.value()) {
                    const auto* line = std::get_if<core::sketch::Line2>(&entity.geometry);
                    if (!line) {
                        continue;
                    }
                    const core::sketch::GeometryRef ref{entity.id, core::sketch::SubElement::Whole};
                    if (util::isForbidden(ref, request.forbiddenObjects)) {
                        continue;
                    }
                    const auto foot = util::closestPointOnGeometry(center, entity.geometry);
                    if (!foot) {
                        continue;
                    }
                    const double lineDistance = geometry::math::distance(center, *foot);
                    if (std::abs(lineDistance - requestedRadius) >
                        camera.screenLogicalToWorld(kRayTolerancePixels)) {
                        continue;
                    }
                    if (util::distancePixels(camera, request.cursor, *foot) > kRayTolerancePixels) {
                        continue;
                    }

                    const geometry::Vec2 lineDirection = geometry::math::subtract(line->end, line->start);
                    const double lineLength = geometry::math::length(lineDirection);
                    if (lineLength <= kEpsilon) {
                        continue;
                    }
                    const geometry::Vec2 guideEnd = geometry::math::add(*foot,
                        geometry::math::multiply(lineDirection,
                            camera.screenLogicalToWorld(100.0) / lineLength));
                    SnapCandidate candidate;
                    candidate.result.empty = false;
                    candidate.result.point = util::toPoint(*foot);
                    util::setSnapObjects(candidate.result.pointSnap, SnapKind::Coincident, ref);
                    util::setSnapObjects(candidate.result.directionSnap, SnapKind::Tangent, ref);
                    candidate.participatingRays.push_back(RaySnap{TypeRays::TangentRay, ref, util::toLine(*foot, guideEnd)});
                    candidate.distancePixels = util::distancePixels(camera, request.cursor, *foot);
                    candidate.priority = 1000;
                    candidates.push_back(std::move(candidate));
                }
            }
        }
    }

    for (const auto& [ref, geometryValue] : sources) {
        const auto circle = supportingCircle(geometryValue);
        if (!circle) {
            continue;
        }
        if (curveBody) {
            auto point = util::closestPointOnGeometry(request.cursor, geometryValue);
            if (!point || util::distancePixels(camera, request.cursor, *point) > kRayTolerancePixels) {
                continue;
            }
            const geometry::Vec2 radial = geometry::math::subtract(*point, circle->center);
            const geometry::Vec2 tangent{-radial.y, radial.x};
            SnapCandidate candidate;
            candidate.result.empty = false;
            candidate.result.point = util::toPoint(*point);
            util::setSnapObjects(candidate.result.pointSnap, SnapKind::Coincident, ref);
            util::setSnapObjects(candidate.result.directionSnap, SnapKind::Tangent, ref);
            const double tangentLength = geometry::math::length(tangent);
            if (tangentLength > kEpsilon) {
                const auto end = geometry::math::add(*point, geometry::math::multiply(
                    tangent, camera.screenLogicalToWorld(100.0) / tangentLength));
                candidate.participatingRays.push_back(RaySnap{TypeRays::TangentRay, ref, util::toLine(*point, end)});
            }
            candidate.distancePixels = util::distancePixels(camera, request.cursor, *point);
            candidate.priority = 100; // same as body Coincident; PointSnap endpoint/midpoint priorities win
            candidates.push_back(std::move(candidate));
        } else {
            appendCircleTangentRays(candidates, request, camera, *circle, ref);
        }
    }
    if (curveBody) {
        return candidates;
    }
    const auto entities = sketch.entities();
    if (!entities) {
        return candidates;
    }

    // A tangent ray may be anchored by coincidence with any other object.
    // In that case the coincidence point, not the free ray projection, is
    // the cursor anchor; both relations are retained in the result.
    const std::size_t tangentCount = candidates.size();
    std::vector<SnapCandidate> tangentCoincidences;
    for (std::size_t i = 0; i < tangentCount; ++i) {
        const auto& tangent = candidates[i];
        if (tangent.participatingRays.empty() || tangent.result.directionSnap.kind != DirectionSnapTypes::Tangent) {
            continue;
        }
        const geometry::Vec2 origin = tangent.participatingRays.front().ray.start;
        const geometry::Vec2 direction = geometry::math::subtract(tangent.participatingRays.front().ray.end, origin);
        const double len2 = geometry::math::lengthSquared(direction);
        if (len2 <= kEpsilon) {
            continue;
        }
        for (const auto& entity : entities.value()) {
            const core::sketch::GeometryRef target{entity.id, core::sketch::SubElement::Whole};
            if (util::isForbidden(target, request.forbiddenObjects)) {
                continue;
            }
            const auto point = util::closestPointOnGeometry(request.cursor, entity.geometry);
            if (!point || util::distancePixels(camera, request.cursor, *point) > kRayTolerancePixels) {
                continue;
            }
            const geometry::Vec2 delta = geometry::math::subtract(*point, origin);
            const double t = geometry::math::dot(delta, direction) / len2;
            if (t < -kWorldEpsilon) {
                continue;
            }
            const geometry::Vec2 projected = geometry::math::add(origin, geometry::math::multiply(direction, t));
            if (util::distancePixels(camera, *point, projected) > kRayTolerancePixels) {
                continue;
            }
            SnapCandidate combined;
            combined.result.empty = false;
            combined.result.point = util::toPoint(*point);
            combined.result.directionSnap = tangent.result.directionSnap;
            combined.participatingRays = tangent.participatingRays;
            util::setSnapObjects(combined.result.pointSnap, SnapKind::Coincident, target);
            combined.distancePixels = util::distancePixels(camera, request.cursor, *point);
            combined.priority = tangent.priority + 20;
            tangentCoincidences.push_back(std::move(combined));
        }
    }
    // Preserve special point semantics when the tangent ray passes through an
    // existing endpoint/center or a line midpoint. This creates one shared
    // anchor carrying Tangent + Coincident/Midpoint rather than a free tangent
    // projection competing with the point snap.
    for (std::size_t i = 0; i < tangentCount; ++i) {
        const auto& tangent = candidates[i];
        if (tangent.participatingRays.empty() || tangent.result.directionSnap.kind != DirectionSnapTypes::Tangent) {
            continue;
        }
        const geometry::Vec2 origin = tangent.participatingRays.front().ray.start;
        const geometry::Vec2 direction = geometry::math::subtract(tangent.participatingRays.front().ray.end, origin);
        const double len2 = geometry::math::lengthSquared(direction);
        if (len2 <= kEpsilon) {
            continue;
        }

        auto appendPointEvent = [&](geometry::Vec2 point, core::sketch::GeometryRef target,
                                    SnapKind pointKind, int priority) {
            if (util::distancePixels(camera, request.cursor, point) > kRayTolerancePixels) {
                return;
            }
            const geometry::Vec2 delta = geometry::math::subtract(point, origin);
            const double t = geometry::math::dot(delta, direction) / len2;
            if (t < -kWorldEpsilon) {
                return;
            }
            const geometry::Vec2 projected = geometry::math::add(origin, geometry::math::multiply(direction, t));
            if (util::distancePixels(camera, point, projected) > kRayTolerancePixels) {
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

        for (const auto& element : util::pointElements(sketch, request.forbiddenObjects)) {
            appendPointEvent(element.position, element.ref, SnapKind::Coincident, tangent.priority + 25);
        }

        for (const auto& entity : entities.value()) {
            const auto midpoint = util::midpointOf(entity);
            if (midpoint) {
                const core::sketch::GeometryRef target{entity.id, core::sketch::SubElement::Whole};
                if (!util::isForbidden(target, request.forbiddenObjects)) {
                    appendPointEvent(*midpoint, target, SnapKind::Midpoint, tangent.priority + 30);
                }
            }
        }
    }

    candidates.insert(candidates.end(), tangentCoincidences.begin(), tangentCoincidences.end());
    return candidates;
}
}
