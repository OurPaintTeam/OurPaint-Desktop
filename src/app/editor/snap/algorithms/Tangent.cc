#include "Tangent.h"

#include "CameraMetrics.h"
#include "NurbsGeometry.h"
#include "DirectionProjection.h"
#include "GeometryRefUtils.h"
#include "SketchGeometryProvider.h"
#include "SnapObjectUtils.h"
#include "SnapPolicy.h"
#include "geometry/primitives/ArcAlgorithms.h"
#include "geometry/primitives/VectorMath.h"
#include "geometry/relations/PointCurveTangency.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <utility>
#include <variant>

namespace snap::collectors::tangent {
namespace {
constexpr double kRayTolerancePixels = kDefaultSnapTolerances.pointCapturePixels;
constexpr double kEpsilon = kDefaultSnapTolerances.directionVectorEpsilon;
constexpr double kWorldEpsilon = kDefaultSnapTolerances.worldGeometryEpsilon;


struct SupportingCircle {
    geometry::Vec2 center;
    double radius = 0.0;
};


std::optional<SupportingCircle> supportingCircle(const core::sketch::SketchGeometry& geometry) {
    if (const auto* circle = std::get_if<core::sketch::Circle2>(&geometry)) {
        if (!geometry::math::isFinite(*circle) || circle->radius <= geometry::math::epsilon) {
            return std::nullopt;
        }
        return SupportingCircle{circle->center, std::abs(circle->radius)};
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


core::sketch::Line2 makeRaySegment(geometry::Vec2 source, geometry::Vec2 direction,
                                   const app::SketchProjection& camera) {
    const double length = geometry::math::length(direction);
    if (length <= kEpsilon) {
        return core::sketch::Line2{source, source};
    }
    const geometry::Vec2 end = geometry::math::add(
        source, geometry::math::multiply(direction, (100.0 / camera.pixelsPerUnit()) / length));
    return core::sketch::Line2{source, end};
}


void appendTangentDirection(
    std::vector<SnapCandidate>& candidates,
    const SnapRequest& request,
    const app::SketchProjection& camera,
    geometry::Vec2 anchor,
    geometry::Vec2 directionFromAnchor,
    geometry::Vec2 raySource,
    geometry::Vec2 rayDirection,
    core::sketch::GeometryRef ref) {
    if (geometry::math::lengthSquared(directionFromAnchor) <= kEpsilon ||
        geometry::math::lengthSquared(rayDirection) <= kEpsilon) {
        return;
    }

    const geometry::Vec2 cursorVector = geometry::math::subtract(request.cursor, anchor);
    const double cursorLength = geometry::math::length(cursorVector);
    const double directionLength = geometry::math::length(directionFromAnchor);
    if (cursorLength <= kEpsilon || directionLength <= kEpsilon) {
        return;
    }
    const double cosine = geometry::math::dot(cursorVector, directionFromAnchor) / (cursorLength * directionLength);
    if (cosine < std::cos(kDefaultSnapTolerances.angularToleranceDegrees * 0.017453292519943295)) {
        return;
    }

    const auto projection = util::projectCursorToDirection(request.cursor, anchor, directionFromAnchor, true, camera);
    if (!projection || projection->distancePixels > kRayTolerancePixels) {
        return;
    }

    // The tangent ray starts at its actual contact point on the circle. The
    // direction is fixed; only the segment length follows the cursor.
    const auto rayProjection = util::projectCursorToDirection(request.cursor, raySource, rayDirection, true, camera);
    const geometry::Vec2 rayEnd = rayProjection.has_value()
                                      ? rayProjection->point
                                      : makeRaySegment(raySource, rayDirection, camera).end;

    SnapCandidate candidate;
    candidate.result.empty = false;
    candidate.result.point = util::toPoint(projection->point);
    util::setSnapObjects(candidate.result.directionSnap, DirectionSnapTypes::Tangent, ref);
    candidate.directionalConstraints.push_back({anchor, directionFromAnchor, true});
    candidate.participatingRays.push_back(
        RaySnap{TypeRays::TangentRay, ref, core::sketch::Line2{raySource, rayEnd}});
    candidate.distancePixels = projection->distancePixels;
    candidate.priority = directionSnapPriority(DirectionSnapTypes::Tangent);
    candidate.sourcePriority = 1;
    candidates.push_back(std::move(candidate));
}


void appendTangentCandidate(
    std::vector<SnapCandidate>& candidates,
    const SnapRequest& request,
    const app::SketchProjection& camera,
    geometry::Vec2 anchor,
    geometry::Vec2 tangentPoint,
    core::sketch::GeometryRef ref) {
    // Tangency constrains the supporting line. Orient the snap and the visible
    // guide independently, so either side of the line start can be captured.
    auto directionFromAnchor = geometry::math::subtract(tangentPoint, anchor);
    const auto cursorFromAnchor = geometry::math::subtract(request.cursor, anchor);
    if (geometry::math::dot(directionFromAnchor, cursorFromAnchor) < 0.0) {
        directionFromAnchor = geometry::math::multiply(directionFromAnchor, -1.0);
    }

    auto guideDirection = geometry::math::subtract(anchor, tangentPoint);
    const auto cursorFromContact = geometry::math::subtract(request.cursor, tangentPoint);
    if (geometry::math::dot(guideDirection, cursorFromContact) < 0.0) {
        guideDirection = geometry::math::multiply(guideDirection, -1.0);
    }
    appendTangentDirection(candidates, request, camera, anchor,
                           directionFromAnchor, tangentPoint, guideDirection, ref);
}


void appendCircleCenterRay(
    std::vector<SnapCandidate>& candidates,
    const SnapRequest& request,
    const app::SketchProjection& camera,
    geometry::Vec2 anchor,
    const SupportingCircle& circle,
    core::sketch::GeometryRef ref) {
    const geometry::Vec2 toCenter = geometry::math::subtract(circle.center, anchor);
    const double distance = geometry::math::length(toCenter);
    if (distance <= kEpsilon) {
        return;
    }

    const auto projection = util::projectCursorToDirection(request.cursor, anchor, toCenter, true, camera);
    if (!projection || projection->distancePixels > kRayTolerancePixels) {
        return;
    }

    // The visible segment starts at the far side of the supporting circle and
    // runs through the center toward the line start/cursor.
    const geometry::Vec2 unitCenter = geometry::math::multiply(toCenter, 1.0 / distance);
    const geometry::Vec2 opposite = geometry::math::add(
        circle.center, geometry::math::multiply(unitCenter, circle.radius));
    const geometry::Vec2 rayDirection = geometry::math::subtract(anchor, opposite);
    const auto rayProjection = util::projectCursorToDirection(request.cursor, opposite, rayDirection, true, camera);
    const geometry::Vec2 rayEnd = rayProjection.has_value()
                                      ? rayProjection->point
                                      : makeRaySegment(opposite, rayDirection, camera).end;

    SnapCandidate candidate;
    candidate.result.empty = false;
    candidate.result.point = util::toPoint(projection->point);
    candidate.participatingRays.push_back(
        RaySnap{TypeRays::CircleCenterRay, ref, core::sketch::Line2{opposite, rayEnd}});
    candidate.distancePixels = projection->distancePixels;
    candidate.priority = raysSnapPriority(TypeRays::CircleCenterRay);
    candidates.push_back(std::move(candidate));
}


void appendCircleTangentRays(
    std::vector<SnapCandidate>& candidates,
    const SnapRequest& request,
    const app::SketchProjection& camera,
    const SupportingCircle& circle,
    core::sketch::GeometryRef ref) {
    const auto anchor = constructionStartPoint(request);
    if (!anchor) {
        return;
    }

    appendCircleCenterRay(candidates, request, camera, *anchor, circle, ref);

    const geometry::Vec2 fromCenter = geometry::math::subtract(*anchor, circle.center);
    const double distanceSquared = geometry::math::lengthSquared(fromCenter);
    const double radiusSquared = circle.radius * circle.radius;
    if (distanceSquared < radiusSquared - kWorldEpsilon) {
        return;
    }

    // A line start on the circle already is the tangent point.
    if (std::abs(distanceSquared - radiusSquared) <= kWorldEpsilon) {
        const geometry::Vec2 tangentDirection{-fromCenter.y, fromCenter.x};
        if (geometry::math::lengthSquared(tangentDirection) <= kEpsilon) {
            return;
        }
        appendTangentDirection(candidates, request, camera, *anchor, tangentDirection,
                               *anchor, tangentDirection, ref);
        appendTangentDirection(candidates, request, camera, *anchor,
                               geometry::math::multiply(tangentDirection, -1.0),
                               *anchor, geometry::math::multiply(tangentDirection, -1.0), ref);
        return;
    }

    const auto tangentPoints = geometry::relations::pointTangenciesToCircle(
        *anchor, request.cursor, circle.center, circle.radius);
    for (const auto& tangentPoint : tangentPoints) {
        appendTangentCandidate(candidates, request, camera, *anchor, tangentPoint.point, ref);
    }
}


void appendNurbsTangentRays(
    std::vector<SnapCandidate>& candidates,
    const SnapRequest& request,
    const app::SketchProjection& camera,
    const core::sketch::NurbsCurve2& curve,
    core::sketch::GeometryRef ref,
    geometry::Vec2 anchor) {
    const auto evaluated = util::nurbs::makeCurve(curve);
    if (!evaluated) {
        return;
    }

    const double first = util::nurbs::firstParameter(*evaluated);
    const double last = util::nurbs::lastParameter(*evaluated);
    const auto samples = util::nurbs::adaptiveSamples(curve, std::max(kWorldEpsilon * 8.0, 1e-6), 12);
    if (samples.size() < 2) {
        return;
    }

    auto tangentEquation = [&](double parameter) -> std::optional<double> {
        const auto point = util::nurbs::pointAt(*evaluated, parameter);
        const auto tangent = util::nurbs::tangentAt(*evaluated, parameter);
        if (!point || !tangent) {
            return std::nullopt;
        }
        return geometry::math::cross(geometry::math::subtract(*point, anchor), *tangent);
    };

    auto appendAt = [&](double parameter) {
        const auto point = util::nurbs::pointAt(*evaluated, parameter);
        const auto tangent = util::nurbs::tangentAt(*evaluated, parameter);
        if (!point || !tangent || geometry::math::distance(*point, anchor) <= kWorldEpsilon) {
            return;
        }

        geometry::Vec2 rayDirection = *tangent;
        const geometry::Vec2 towardAnchor = geometry::math::subtract(anchor, *point);
        if (geometry::math::dot(rayDirection, towardAnchor) < 0.0) {
            rayDirection = geometry::math::multiply(rayDirection, -1.0);
        }
        const std::size_t beforeCount = candidates.size();
        appendTangentDirection(candidates, request, camera, anchor,
                               geometry::math::subtract(*point, anchor), *point,
                               rayDirection, ref);
        if (candidates.size() > beforeCount) {
            const bool duplicate = std::any_of(candidates.begin(), candidates.end() - 1,
                                               [&](const SnapCandidate& existing) {
                                                   return existing.result.directionSnap.kind == DirectionSnapTypes::Tangent &&
                                                          existing.result.directionSnap.object == ref &&
                                                          !existing.participatingRays.empty() &&
                                                          geometry::math::distance(existing.participatingRays.front().ray.start, *point) <= kWorldEpsilon;
                                               });
            if (duplicate) {
                candidates.pop_back();
            }
        }
    };

    for (std::size_t i = 0; i + 1 < samples.size(); ++i) {
        const double u0 = std::clamp(samples[i].parameter, first, last);
        const double u1 = std::clamp(samples[i + 1].parameter, first, last);
        if (!(u0 < u1)) {
            continue;
        }
        const auto f0 = tangentEquation(u0);
        const auto f1 = tangentEquation(u1);
        if (!f0 || !f1 || !std::isfinite(*f0) || !std::isfinite(*f1)) {
            continue;
        }

        if (std::abs(*f0) <= kWorldEpsilon) {
            appendAt(u0);
        }
        if ((*f0 < 0.0) == (*f1 < 0.0) && std::abs(*f1) > kWorldEpsilon) {
            continue;
        }

        double left = u0;
        double right = u1;
        double leftValue = *f0;
        for (int iteration = 0; iteration < 40; ++iteration) {
            const double middle = (left + right) * 0.5;
            const auto middleValue = tangentEquation(middle);
            if (!middleValue || !std::isfinite(*middleValue)) {
                break;
            }
            if (std::abs(*middleValue) <= 1e-12) {
                left = right = middle;
                break;
            }
            if ((*middleValue < 0.0) == (leftValue < 0.0)) {
                left = middle;
                leftValue = *middleValue;
            } else {
                right = middle;
            }
        }
        appendAt((left + right) * 0.5);
    }
    if (std::abs(tangentEquation(last).value_or(std::numeric_limits<double>::infinity())) <= kWorldEpsilon) {
        appendAt(last);
    }
}
} // namespace

std::vector<SnapCandidate> collect(const SnapRequest& request,
                                   const core::sketch::Sketch& sketch, const app::SketchProjection& camera) {
    std::vector<SnapCandidate> candidates;
    const SnapPolicy policy = snapPolicyFor(request.primitive, request.drawState);

    // Body Tangent PointSnap is independent of ray generation. Test active
    // lines as infinite supporting lines so their continuation can also be
    // tangent to the circle/arc being constructed.
    if (policy.allows(PointSnapTypes::Tangent) && request.geometryObject) {
        const auto circle = supportingCircle(*request.geometryObject);
        if (circle) {
            // Point tangency is a model-wide geometric relation, not an
            // active-selection feature. Search every existing line.
            const auto sketchLines = sketch.lines();
            if (sketchLines)
                for (const auto& entity : sketchLines.value()) {
                    const core::sketch::GeometryRef ref{entity.id, core::sketch::SubElement::Whole};
                    if (util::isForbidden(ref, request.forbiddenObjects)) {
                        continue;
                    }
                    const auto* line = std::get_if<core::sketch::Line2>(&entity.geometry);
                    if (!line) {
                        continue;
                    }
                    const geometry::Vec2 lineDirection = geometry::math::subtract(line->end, line->start);
                    const double lineLengthSquared = geometry::math::lengthSquared(lineDirection);
                    if (lineLengthSquared <= kEpsilon) {
                        continue;
                    }
                    const double parameter = geometry::math::dot(
                                                 geometry::math::subtract(circle->center, line->start), lineDirection) / lineLengthSquared;
                    const geometry::Vec2 contact = geometry::math::add(
                        line->start, geometry::math::multiply(lineDirection, parameter));
                    const double centerDistance = geometry::math::distance(circle->center, contact);
                    const double radiusTolerance = (kRayTolerancePixels / camera.pixelsPerUnit());
                    if (std::abs(centerDistance - circle->radius) > radiusTolerance) {
                        continue;
                    }
                    if (const auto* arc = std::get_if<core::sketch::Arc2>(&*request.geometryObject)) {
                        if (!geometry::primitives::isPointOnArc(
                            contact, *arc, radiusTolerance / std::max(1.0, circle->radius), kWorldEpsilon)) {
                            continue;
                        }
                    }
                    const double cursorDistance = util::distancePixels(camera, request.cursor, contact);
                    if (cursorDistance > kRayTolerancePixels) {
                        continue;
                    }
                    SnapCandidate candidate;
                    candidate.result.empty = false;
                    candidate.result.point = util::toPoint(contact);
                    util::setSnapObjects(candidate.result.pointSnap, PointSnapTypes::Tangent, ref);
                    candidate.distancePixels = cursorDistance;
                    candidate.priority = pointSnapPriority(PointSnapTypes::Tangent);
                    candidate.sourcePriority = 1;
                    candidates.push_back(std::move(candidate));
                }
        }
    }

    const bool lineEnd = request.primitive == PrimitiveType::Line && request.drawState == DrawState::End &&
                         !!constructionStartPoint(request).has_value();
    // Tangent/through-center rays from active circles and arcs are a Line End
    // interaction only. Do not expose this ray family for Point, Line Start,
    // Circle Center, or Arc Center/Start/End.
    if (!lineEnd) {
        return candidates;
    }

    // Circle-center rays are limited to circles/arcs; tangent rays also support NURBS.
    for (const auto& ref : request.activeObjects) {
        if (util::isForbidden(ref, request.forbiddenObjects)) {
            continue;
        }
        auto geometry = util::geometryOf(sketch, ref);
        if (!geometry) {
            continue;
        }
        const auto circle = supportingCircle(*geometry);
        if (circle) {
            appendCircleTangentRays(candidates, request, camera, *circle, ref);
            continue;
        }
        if (const auto* nurbs = std::get_if<core::sketch::NurbsCurve2>(&*geometry)) {
            const auto anchor = constructionStartPoint(request);
            if (anchor) {
                appendNurbsTangentRays(candidates, request, camera, *nurbs, ref, *anchor);
            }
        }
    }
    return candidates;
}
} // namespace snap::collectors::tangent