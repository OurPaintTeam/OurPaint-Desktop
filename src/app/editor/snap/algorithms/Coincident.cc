#include "Coincident.h"

#include "CameraMetrics.h"
#include "GeometryQueries.h"
#include "SketchGeometryProvider.h"
#include "SnapObjectUtils.h"
#include "SnapPolicy.h"
#include "geometry/primitives/VectorMath.h"
#include "geometry/primitives/ArcAlgorithms.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <type_traits>
#include <variant>

#include "NurbsGeometry.h"
#include "geometry/primitives/SegmentAlgorithms.h"

namespace snap::collectors::coincident {
namespace {
constexpr double kPointCapturePixels        = kDefaultSnapTolerances.pointCapturePixels;
constexpr double kWorldEpsilon              = kDefaultSnapTolerances.worldGeometryEpsilon;
constexpr double kCircleSquareCapturePixels = kDefaultSnapTolerances.circleSquareCapturePixels;
constexpr double kBodyTolerancePixels       = kDefaultSnapTolerances.pointCapturePixels;

std::optional<geometry::Vec2> tangentDirectionAt(const core::sketch::SketchGeometry& geometryValue, geometry::Vec2 point) {
    return std::visit(
        [&](const auto& value) -> std::optional<geometry::Vec2> {
            using T = std::decay_t<decltype(value)>;

            if constexpr (std::is_same_v<T, core::sketch::Line2>) {
                const geometry::Vec2 direction = geometry::math::subtract(value.end, value.start);
                if (geometry::math::lengthSquared(direction) <= kDefaultSnapTolerances.directionVectorEpsilon) {
                    return std::nullopt;
                }
                return direction;
            } else if constexpr (std::is_same_v<T, core::sketch::Circle2>) {
                const geometry::Vec2 radial = geometry::math::subtract(point, value.center);
                if (geometry::math::lengthSquared(radial) <= kDefaultSnapTolerances.directionVectorEpsilon) {
                    return std::nullopt;
                }
                return geometry::Vec2{-radial.y, radial.x};
            } else if constexpr (std::is_same_v<T, core::sketch::Arc2>) {
                if (!geometry::primitives::isPointOnArc(point, value, kDefaultSnapTolerances.worldGeometryEpsilon,
                                                        kDefaultSnapTolerances.worldGeometryEpsilon)) {
                    return std::nullopt;
                }
                const geometry::Vec2 radial = geometry::math::subtract(point, value.center);
                if (geometry::math::lengthSquared(radial) <= kDefaultSnapTolerances.directionVectorEpsilon) {
                    return std::nullopt;
                }
                return geometry::Vec2{-radial.y, radial.x};
            } else if constexpr (std::is_same_v<T, core::sketch::NurbsCurve2>) {
                const auto closest = util::nurbs::closestPointAndParameter(point, value);
                if (!closest || geometry::math::distance(point, closest->point) > kWorldEpsilon) {
                    return std::nullopt;
                }
                const auto curve = util::nurbs::makeCurve(value);
                return curve ? util::nurbs::tangentAt(*curve, closest->parameter) : std::nullopt;
            } else {
                return std::nullopt;
            }
        },
        geometryValue);
}

struct SupportingCircle {
    geometry::Vec2 center;
    double radius = 0.0;
};

std::optional<SupportingCircle> supportingCircle(const core::sketch::SketchGeometry& geometryValue) {
    if (const auto* circle = std::get_if<core::sketch::Circle2>(&geometryValue)) {
        if (!geometry::math::isFinite(*circle) || std::abs(circle->radius) <= geometry::math::epsilon) {
            return std::nullopt;
        }
        return SupportingCircle{circle->center, std::abs(circle->radius)};
    }
    if (const auto* arc = std::get_if<core::sketch::Arc2>(&geometryValue)) {
        const auto radius = geometry::primitives::arcRadius(*arc);
        if (radius && *radius > geometry::math::epsilon) {
            return SupportingCircle{arc->center, *radius};
        }
    }
    return std::nullopt;
}

bool supportsContact(const core::sketch::SketchGeometry& geometryValue, geometry::Vec2 point, double tolerance) {
    if (const auto* arc = std::get_if<core::sketch::Arc2>(&geometryValue)) {
        const auto radius = geometry::primitives::arcRadius(*arc);
        return radius && geometry::primitives::isPointOnArc(
            point, *arc, tolerance / std::max(1.0, *radius), kWorldEpsilon);
    }
    return std::holds_alternative<core::sketch::Circle2>(geometryValue);
}

std::optional<geometry::Vec2> circleTangencyPoint(const SnapRequest& request, const app::SketchProjection& camera,
                                                  const core::sketch::SketchGeometry& drawnGeometry,
                                                  const core::sketch::SketchGeometry& otherGeometry) {
    const auto drawn = supportingCircle(drawnGeometry);
    const auto other = supportingCircle(otherGeometry);
    if (!drawn || !other) {
        return std::nullopt;
    }

    const geometry::Vec2 centers = geometry::math::subtract(other->center, drawn->center);
    const double centerDistance = geometry::math::length(centers);
    if (centerDistance <= kDefaultSnapTolerances.directionVectorEpsilon) {
        return std::nullopt;
    }

    const double tolerance = (kPointCapturePixels / camera.pixelsPerUnit());
    const double externalError = std::abs(centerDistance - (drawn->radius + other->radius));
    const double internalError = std::abs(centerDistance - std::abs(drawn->radius - other->radius));
    if (std::min(externalError, internalError) > tolerance) {
        return std::nullopt;
    }

    const geometry::Vec2 unit = geometry::math::multiply(centers, 1.0 / centerDistance);
    geometry::Vec2 drawnContact;
    geometry::Vec2 otherContact;
    if (externalError <= internalError) {
        drawnContact = geometry::math::add(drawn->center, geometry::math::multiply(unit, drawn->radius));
        otherContact = geometry::math::subtract(other->center, geometry::math::multiply(unit, other->radius));
    } else if (drawn->radius >= other->radius) {
        drawnContact = geometry::math::add(drawn->center, geometry::math::multiply(unit, drawn->radius));
        otherContact = geometry::math::add(other->center, geometry::math::multiply(unit, other->radius));
    } else {
        drawnContact = geometry::math::subtract(drawn->center, geometry::math::multiply(unit, drawn->radius));
        otherContact = geometry::math::subtract(other->center, geometry::math::multiply(unit, other->radius));
    }
    const geometry::Vec2 contact = geometry::math::multiply(
        geometry::math::add(drawnContact, otherContact), 0.5);

    if (!supportsContact(drawnGeometry, contact, tolerance) || !supportsContact(otherGeometry, contact, tolerance) ||
        util::distancePixels(camera, request.cursor, contact) > kPointCapturePixels) {
        return std::nullopt;
    }
    return contact;
}

std::optional<geometry::Vec2> tangentTouchPoint(const SnapRequest& request, const app::SketchProjection& camera,
                                                const core::sketch::SketchGeometry& drawnGeometry,
                                                const core::sketch::SketchGeometry& otherGeometry) {
    const auto otherPoint = util::closestPointOnGeometry(request.cursor, otherGeometry);
    if (!otherPoint || util::distancePixels(camera, request.cursor, *otherPoint) > kPointCapturePixels) {
        return std::nullopt;
    }

    // Tangent means actual contact between the two bodies, not just two
    // independent bodies near the cursor. The contact point must lie on the
    // drawn geometry as well as on the touched geometry.
    const auto drawnPoint = util::closestPointOnGeometry(*otherPoint, drawnGeometry);
    if (!drawnPoint || geometry::math::distance(*drawnPoint, *otherPoint) >
                          kDefaultSnapTolerances.worldGeometryEpsilon) {
        return std::nullopt;
    }

    const auto drawnDirection = tangentDirectionAt(drawnGeometry, *drawnPoint);
    const auto otherDirection = tangentDirectionAt(otherGeometry, *otherPoint);
    if (!drawnDirection || !otherDirection) {
        return std::nullopt;
    }

    // Parallel tangents mean the bodies touch without crossing. A transversal
    // crossing is an intersection, not a Tangent point snap.
    const double scale = geometry::math::length(*drawnDirection) * geometry::math::length(*otherDirection);
    if (scale <= kDefaultSnapTolerances.directionVectorEpsilon) {
        return std::nullopt;
    }
    const bool tangent = std::abs(geometry::math::cross(*drawnDirection, *otherDirection)) <=
                         kDefaultSnapTolerances.rayCollinearityEpsilon * scale;
    if (!tangent) {
        return std::nullopt;
    }
    return otherPoint;
}
}  // namespace

std::vector<SnapCandidate> collect(const SnapRequest&          request,
                                   const core::sketch::Sketch& sketch, const app::SketchProjection& camera,
                                   std::optional<core::sketch::GeometryRef> pickedObject) {
    std::vector<SnapCandidate> candidates;
    const auto&                forbidden = request.forbiddenObjects;
    const SnapPolicy           policy    = snapPolicyFor(request.primitive, request.drawState);

    auto addCandidate = [&](core::sketch::Vec2                  point, core::sketch::GeometryRef ref,
                            PointSnapTypes                      kind, double                     tolerance, int priority, bool soft = false,
                            const core::sketch::SketchGeometry* softGeometry                                                        = nullptr) {
        if (kind == PointSnapTypes::None || !policy.allows(kind)) {
            return;
        }

        const double distance = util::distancePixels(camera, request.cursor, point);
        if (distance > tolerance) {
            return;
        }

        SnapCandidate candidate;
        candidate.result.empty = false;
        candidate.result.point = core::sketch::Point2{point};
        util::setSnapObjects(candidate.result.pointSnap, kind, ref);
        candidate.distancePixels = distance;
        candidate.priority       = priority;
        if (soft && softGeometry != nullptr) {
            candidate.softPositionConstraints.push_back(
                {point, (kBodyTolerancePixels / camera.pixelsPerUnit()), *softGeometry});
        }
        candidates.push_back(std::move(candidate));
    };

    // Explicit model point-elements: standalone points, curve endpoints and centers.
    for (const auto& element : util::pointElements(sketch, forbidden)) {
        const PointSnapTypes kind = util::pointSnapTypeForRef(element.ref);
        addCandidate(element.position, element.ref, kind,
                     kPointCapturePixels, pointSnapPriority(kind));
    }

    // Point elements above are global. Tangency is searched globally below;
    // only generic Body and Quadrant candidates depend on the picked object.
    auto entities = sketch.entities();
    if (!entities) {
        return candidates;
    }

    // Tangency is a geometric relation, not an active-selection relation.
    if (policy.allows(PointSnapTypes::Tangent) && request.geometryObject) {
        for (const auto& entity : entities.value()) {
            const core::sketch::GeometryRef ref{entity.id, core::sketch::SubElement::Whole};
            if (util::isForbidden(ref, forbidden)) {
                continue;
            }
            auto tangentPoint = circleTangencyPoint(request, camera, *request.geometryObject, entity.geometry);
            if (!tangentPoint) {
                tangentPoint = tangentTouchPoint(request, camera, *request.geometryObject, entity.geometry);
            }
            if (tangentPoint) {
                addCandidate(*tangentPoint, ref, PointSnapTypes::Tangent,
                             kPointCapturePixels, pointSnapPriority(PointSnapTypes::Tangent), true,
                             &entity.geometry);
            }
        }
    }

    if (!pickedObject || pickedObject->sub != core::sketch::SubElement::Whole) {
        return candidates;
    }

    for (const auto& entity : entities.value()) {
        if (entity.id != pickedObject->entity) {
            continue;
        }

        const core::sketch::GeometryRef ref{entity.id, core::sketch::SubElement::Whole};
        if (util::isForbidden(ref, forbidden)) {
            continue;
        }

        if (const auto* circle = std::get_if<core::sketch::Circle2>(&entity.geometry)) {
            if (policy.allows(PointSnapTypes::Quadrant)) {
                const double             radius      = std::abs(circle->radius);
                const core::sketch::Vec2 cardinals[] = {
                        {circle->center.x + radius, circle->center.y},
                        {circle->center.x, circle->center.y + radius},
                        {circle->center.x - radius, circle->center.y},
                        {circle->center.x, circle->center.y - radius}
                    };
                for (const auto& point : cardinals) {
                    addCandidate(point, ref, PointSnapTypes::Quadrant,
                                 kCircleSquareCapturePixels, pointSnapPriority(PointSnapTypes::Quadrant));
                }
            }
        } else if (const auto* arc = std::get_if<core::sketch::Arc2>(&entity.geometry)) {
            const auto radius = geometry::primitives::arcRadius(*arc);
            if (radius && policy.allows(PointSnapTypes::Quadrant)) {
                const core::sketch::Vec2 cardinals[] = {
                        {arc->center.x + *radius, arc->center.y},
                        {arc->center.x, arc->center.y + *radius},
                        {arc->center.x - *radius, arc->center.y},
                        {arc->center.x, arc->center.y - *radius}
                    };
                for (const auto& point : cardinals) {
                    if (geometry::primitives::isPointOnArc(point, *arc,
                                                           kDefaultSnapTolerances.worldGeometryEpsilon,
                                                           kDefaultSnapTolerances.worldGeometryEpsilon)) {
                        addCandidate(point, ref, PointSnapTypes::Quadrant,
                                     kCircleSquareCapturePixels, pointSnapPriority(PointSnapTypes::Quadrant));
                    }
                }
            }
        }

        // Standalone points are represented by IndependentPoint, not Body.
        if (!std::holds_alternative<core::sketch::Point2>(entity.geometry) && policy.allows(PointSnapTypes::Body)) {
            auto closest = util::closestPointOnGeometry(request.cursor, entity.geometry);
            if (closest) {
                addCandidate(*closest, ref,
                             PointSnapTypes::Body,
                             kBodyTolerancePixels, pointSnapPriority(PointSnapTypes::Body), true,
                             &entity.geometry);
            }
        }

    }

    std::stable_sort(candidates.begin(), candidates.end(), [](const SnapCandidate& a, const SnapCandidate& b) {
        if (a.priority != b.priority) {
            return a.priority > b.priority;
        }
        return a.distancePixels < b.distancePixels;
    });
    return candidates;
}
}  // namespace snap::collectors::coincident
