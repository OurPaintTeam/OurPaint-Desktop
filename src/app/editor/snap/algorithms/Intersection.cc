#include "Intersection.h"

#include "CameraMetrics.h"
#include "GeometryRefUtils.h"
#include "GeometryQueries.h"
#include "NurbsGeometry.h"
#include "SketchGeometryProvider.h"
#include "SnapObjectUtils.h"
#include "SnapPolicy.h"
#include "geometry/primitives/VectorMath.h"
#include "geometry/primitives/ArcAlgorithms.h"
#include "geometry/primitives/SegmentAlgorithms.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <limits>
#include <type_traits>
#include <variant>

#include "geometry/intersections/IntersectionDispatcher.h"

namespace snap::collectors::intersection {
namespace {
constexpr double kIntersectionTolerancePixels = kDefaultSnapTolerances.pointCapturePixels;
constexpr double kPointEpsilon = kDefaultSnapTolerances.worldGeometryEpsilon;
constexpr double kIntersectionMergeTolerance = kDefaultSnapTolerances.geometryMatchEpsilon;


struct ActiveGeometry {
    core::sketch::GeometryRef ref;
    core::sketch::SketchEntity entity;
};


bool isIntersectable(const core::sketch::SketchGeometry& geometry) {
    return std::visit([](const auto& value) {
        using T = std::decay_t<decltype(value)>;
        return std::is_same_v<T, core::sketch::Line2> ||
               std::is_same_v<T, core::sketch::Circle2> ||
               std::is_same_v<T, core::sketch::Arc2> ||
               std::is_same_v<T, core::sketch::NurbsCurve2>;
    }, geometry);
}


std::vector<core::sketch::Line2> nurbsSegments(const core::sketch::NurbsCurve2& curve) {
    std::vector<core::sketch::Line2> segments;
    const auto samples = util::nurbs::adaptiveSamples(curve, std::max(kPointEpsilon * 8.0, 1e-6), 10);
    if (samples.size() < 2) {
        return segments;
    }
    segments.reserve(samples.size() - 1);
    for (std::size_t index = 0; index + 1 < samples.size(); ++index) {
        if (geometry::math::distance(samples[index].point, samples[index + 1].point) > kPointEpsilon) {
            segments.push_back(core::sketch::Line2{samples[index].point, samples[index + 1].point});
        }
    }
    return segments;
}


struct SegmentClosestPair {
    geometry::Vec2 first;
    geometry::Vec2 second;
    double distance = std::numeric_limits<double>::infinity();
};


SegmentClosestPair closestPointsOnSegments(
    const core::sketch::Line2& first, const core::sketch::Line2& second) {
    SegmentClosestPair best;
    auto consider = [&](geometry::Vec2 a, geometry::Vec2 b) {
        const double distance = geometry::math::distance(a, b);
        if (distance < best.distance) {
            best = {a, b, distance};
        }
    };
    if (const auto hit = geometry::intersections::intersectLines(first, second, true)) {
        return {hit->point, hit->point, 0.0};
    }
    if (const auto point = geometry::primitives::closestPointOnSegment(first.start, second)) {
        consider(first.start, *point);
    }
    if (const auto point = geometry::primitives::closestPointOnSegment(first.end, second)) {
        consider(first.end, *point);
    }
    if (const auto point = geometry::primitives::closestPointOnSegment(second.start, first)) {
        consider(*point, second.start);
    }
    if (const auto point = geometry::primitives::closestPointOnSegment(second.end, first)) {
        consider(*point, second.end);
    }
    return best;
}


bool segmentBoundsOverlap(const core::sketch::Line2& first, const core::sketch::Line2& second, double tolerance) {
    const double firstMinX = std::min(first.start.x, first.end.x) - tolerance;
    const double firstMaxX = std::max(first.start.x, first.end.x) + tolerance;
    const double firstMinY = std::min(first.start.y, first.end.y) - tolerance;
    const double firstMaxY = std::max(first.start.y, first.end.y) + tolerance;
    const double secondMinX = std::min(second.start.x, second.end.x);
    const double secondMaxX = std::max(second.start.x, second.end.x);
    const double secondMinY = std::min(second.start.y, second.end.y);
    const double secondMaxY = std::max(second.start.y, second.end.y);
    return firstMaxX >= secondMinX && secondMaxX >= firstMinX &&
           firstMaxY >= secondMinY && secondMaxY >= firstMinY;
}


bool hasCollinearOverlap(const core::sketch::Line2& first, const core::sketch::Line2& second, double tolerance) {
    const geometry::Vec2 firstDirection = geometry::math::subtract(first.end, first.start);
    const geometry::Vec2 secondDirection = geometry::math::subtract(second.end, second.start);
    const double firstLength = geometry::math::length(firstDirection);
    const double secondLength = geometry::math::length(secondDirection);
    if (firstLength <= tolerance || secondLength <= tolerance) {
        return false;
    }
    if (std::abs(geometry::math::cross(firstDirection, secondDirection)) >
        tolerance * firstLength * secondLength) {
        return false;
    }
    if (std::abs(geometry::math::cross(
            geometry::math::subtract(second.start, first.start), firstDirection)) / firstLength > tolerance) {
        return false;
    }
    const double denominator = firstLength * firstLength;
    const double t0 = geometry::math::dot(geometry::math::subtract(second.start, first.start), firstDirection) / denominator;
    const double t1 = geometry::math::dot(geometry::math::subtract(second.end, first.start), firstDirection) / denominator;
    const double overlap = std::min(1.0, std::max(t0, t1)) - std::max(0.0, std::min(t0, t1));
    return overlap * firstLength > tolerance;
}


bool segmentLiesOnGeometry(const core::sketch::Line2& segment,
                           const core::sketch::SketchGeometry& geometryValue, double tolerance) {
    const auto first = util::closestPointOnGeometry(segment.start, geometryValue);
    const auto second = util::closestPointOnGeometry(segment.end, geometryValue);
    return first && second && geometry::math::distance(segment.start, *first) <= tolerance &&
           geometry::math::distance(segment.end, *second) <= tolerance;
}


// Core dispatches analytic line/circle/arc pairs. NURBS is adaptively sampled
// per non-zero knot span through tinynurbs' curve evaluator, then refined on
// the original rational curve. Near-contact seeds also retain tangencies whose
// chord approximations do not cross.
std::vector<geometry::Vec2> intersectionPoints(const ActiveGeometry& first, const ActiveGeometry& second) {
    geometry::IntersectionOptions options;
    options.lineAsSegment = true;

    const auto* firstNurbs = std::get_if<core::sketch::NurbsCurve2>(&first.entity.geometry);
    const auto* secondNurbs = std::get_if<core::sketch::NurbsCurve2>(&second.entity.geometry);
    if (firstNurbs == nullptr && secondNurbs == nullptr) {
        std::vector<geometry::Vec2> points;
        const auto hits = geometry::intersections::intersectGeometries(first.entity, second.entity, options);
        points.reserve(hits.size());
        for (const auto& hit : hits) {
            points.push_back(hit.position);
        }
        return points;
    }

    std::vector<geometry::Vec2> result;
    auto appendSegmentHits = [&](const core::sketch::Line2& segment, core::sketch::EntityId curveId,
                                 const core::sketch::SketchEntity& other) {
        const core::sketch::SketchEntity segmentEntity{curveId, core::sketch::SketchGeometry{segment}, false};
        const auto hits = geometry::intersections::intersectGeometries(segmentEntity, other, options);
        for (const auto& hit : hits) {
            result.push_back(hit.position);
        }
    };

    constexpr double seedTolerance = 4e-6;
    if (firstNurbs != nullptr && secondNurbs != nullptr) {
        const auto firstSegments = nurbsSegments(*firstNurbs);
        const auto secondSegments = nurbsSegments(*secondNurbs);
        for (const auto& firstSegment : firstSegments) {
            for (const auto& secondSegment : secondSegments) {
                if (!segmentBoundsOverlap(firstSegment, secondSegment, seedTolerance)) {
                    continue;
                }
                const core::sketch::SketchEntity firstEntity{first.ref.entity, core::sketch::SketchGeometry{firstSegment}, false};
                const core::sketch::SketchEntity secondEntity{second.ref.entity, core::sketch::SketchGeometry{secondSegment}, false};
                const auto hits = geometry::intersections::intersectGeometries(firstEntity, secondEntity, options);
                for (const auto& hit : hits) {
                    result.push_back(hit.position);
                }

                const auto closest = closestPointsOnSegments(firstSegment, secondSegment);
                if (closest.distance <= seedTolerance &&
                    !hasCollinearOverlap(firstSegment, secondSegment, 1e-10)) {
                    result.push_back(geometry::math::multiply(
                        geometry::math::add(closest.first, closest.second), 0.5));
                }
            }
        }
        return result;
    }

    const auto& nurbs = firstNurbs != nullptr ? *firstNurbs : *secondNurbs;
    const auto& other = firstNurbs != nullptr ? second : first;
    const auto curveId = firstNurbs != nullptr ? first.ref.entity : second.ref.entity;
    for (const auto& segment : nurbsSegments(nurbs)) {
        appendSegmentHits(segment, curveId, other.entity);

        std::optional<geometry::Vec2> representative;
        if (const auto* line = std::get_if<core::sketch::Line2>(&other.entity.geometry)) {
            const auto closest = closestPointsOnSegments(segment, *line);
            if (closest.distance <= seedTolerance && !hasCollinearOverlap(segment, *line, 1e-10)) {
                result.push_back(geometry::math::multiply(
                    geometry::math::add(closest.first, closest.second), 0.5));
            }
            continue;
        } else if (const auto* circle = std::get_if<core::sketch::Circle2>(&other.entity.geometry)) {
            representative = circle->center;
        } else if (const auto* arc = std::get_if<core::sketch::Arc2>(&other.entity.geometry)) {
            representative = arc->center;
        }
        if (representative) {
            const auto onSegment = geometry::primitives::closestPointOnSegment(*representative, segment);
            std::optional<geometry::Vec2> onOther;
            if (onSegment) {
                onOther = util::closestPointOnGeometry(*onSegment, other.entity.geometry);
            }
            if (onSegment && onOther && geometry::math::distance(*onSegment, *onOther) <= seedTolerance &&
                !segmentLiesOnGeometry(segment, other.entity.geometry, 1e-10)) {
                result.push_back(geometry::math::multiply(
                    geometry::math::add(*onSegment, *onOther), 0.5));
            }
        }
    }
    return result;
}


std::optional<geometry::Vec2> refineNurbsIntersection(
    geometry::Vec2 approximate, const ActiveGeometry& first, const ActiveGeometry& second) {
    const auto* firstNurbs = std::get_if<core::sketch::NurbsCurve2>(&first.entity.geometry);
    const auto* secondNurbs = std::get_if<core::sketch::NurbsCurve2>(&second.entity.geometry);
    if (firstNurbs == nullptr && secondNurbs == nullptr) {
        return approximate;
    }

    constexpr double tolerance = std::max(kPointEpsilon * 8.0, 1e-10);
    if (firstNurbs != nullptr && secondNurbs != nullptr) {
        const auto firstCurve = util::nurbs::makeCurve(*firstNurbs);
        const auto secondCurve = util::nurbs::makeCurve(*secondNurbs);
        const auto firstSeed = util::nurbs::closestPointAndParameter(approximate, *firstNurbs);
        const auto secondSeed = util::nurbs::closestPointAndParameter(approximate, *secondNurbs);
        if (!firstCurve || !secondCurve || !firstSeed || !secondSeed) {
            return std::nullopt;
        }

        double u = firstSeed->parameter;
        double v = secondSeed->parameter;
        const double firstMin = util::nurbs::firstParameter(*firstCurve);
        const double firstMax = util::nurbs::lastParameter(*firstCurve);
        const double secondMin = util::nurbs::firstParameter(*secondCurve);
        const double secondMax = util::nurbs::lastParameter(*secondCurve);
        for (int iteration = 0; iteration < 24; ++iteration) {
            const auto p1 = util::nurbs::pointAt(*firstCurve, u);
            const auto p2 = util::nurbs::pointAt(*secondCurve, v);
            const auto d1 = util::nurbs::derivativeAt(*firstCurve, u);
            const auto d2 = util::nurbs::derivativeAt(*secondCurve, v);
            if (!p1 || !p2 || !d1 || !d2) {
                break;
            }
            const geometry::Vec2 delta = geometry::math::subtract(*p1, *p2);
            if (geometry::math::length(delta) <= tolerance) {
                return geometry::math::multiply(geometry::math::add(*p1, *p2), 0.5);
            }
            const double determinant = geometry::math::cross(*d1, *d2);
            if (std::abs(determinant) <= 1e-14) {
                break;
            }
            const double du = -geometry::math::cross(delta, *d2) / determinant;
            const double dv = -geometry::math::cross(delta, *d1) / determinant;
            const double oldError = geometry::math::lengthSquared(delta);
            double scale = 1.0;
            bool accepted = false;
            for (int damping = 0; damping < 8; ++damping) {
                const double nextU = std::clamp(u + du * scale, firstMin, firstMax);
                const double nextV = std::clamp(v + dv * scale, secondMin, secondMax);
                const auto nextP1 = util::nurbs::pointAt(*firstCurve, nextU);
                const auto nextP2 = util::nurbs::pointAt(*secondCurve, nextV);
                if (nextP1 && nextP2 &&
                    geometry::math::lengthSquared(geometry::math::subtract(*nextP1, *nextP2)) < oldError) {
                    u = nextU;
                    v = nextV;
                    accepted = true;
                    break;
                }
                scale *= 0.5;
            }
            if (!accepted) {
                break;
            }
        }
    } else {
        const auto& nurbs = firstNurbs != nullptr ? *firstNurbs : *secondNurbs;
        const auto& other = firstNurbs != nullptr ? second.entity.geometry : first.entity.geometry;
        const auto curve = util::nurbs::makeCurve(nurbs);
        const auto seed = util::nurbs::closestPointAndParameter(approximate, nurbs);
        if (!curve || !seed) {
            return std::nullopt;
        }

        double u = seed->parameter;
        const double minU = util::nurbs::firstParameter(*curve);
        const double maxU = util::nurbs::lastParameter(*curve);
        auto residual = [&](double parameter) -> std::optional<double> {
            const auto point = util::nurbs::pointAt(*curve, parameter);
            if (!point) {
                return std::nullopt;
            }
            if (const auto* line = std::get_if<core::sketch::Line2>(&other)) {
                const auto direction = geometry::math::subtract(line->end, line->start);
                const double length = geometry::math::length(direction);
                if (length <= kPointEpsilon) {
                    return std::nullopt;
                }
                return geometry::math::cross(geometry::math::subtract(*point, line->start), direction) / length;
            }
            if (const auto* circle = std::get_if<core::sketch::Circle2>(&other)) {
                return geometry::math::distance(*point, circle->center) - std::abs(circle->radius);
            }
            if (const auto* arc = std::get_if<core::sketch::Arc2>(&other)) {
                const auto radius = geometry::primitives::arcRadius(*arc);
                if (!radius) {
                    return std::nullopt;
                }
                return geometry::math::distance(*point, arc->center) - *radius;
            }
            return std::nullopt;
        };
        for (int iteration = 0; iteration < 32; ++iteration) {
            const auto point = util::nurbs::pointAt(*curve, u);
            const auto derivative = util::nurbs::derivativeAt(*curve, u);
            const auto value = residual(u);
            if (!point || !derivative || !value || !std::isfinite(*value)) {
                break;
            }
            if (std::abs(*value) <= tolerance) {
                if (const auto* line = std::get_if<core::sketch::Line2>(&other)) {
                    const auto projection = geometry::primitives::projectPointToLine(*point, *line);
                    if (!projection || projection->parameter < -kDefaultSnapTolerances.rayParameterEpsilon ||
                        projection->parameter > 1.0 + kDefaultSnapTolerances.rayParameterEpsilon) {
                        return std::nullopt;
                    }
                }
                if (const auto* arc = std::get_if<core::sketch::Arc2>(&other)) {
                    if (!geometry::primitives::isPointOnArc(*point, *arc, tolerance, tolerance)) {
                        return std::nullopt;
                    }
                }
                return point;
            }

            double derivativeValue = 0.0;
            if (const auto* line = std::get_if<core::sketch::Line2>(&other)) {
                const auto direction = geometry::math::subtract(line->end, line->start);
                const double length = geometry::math::length(direction);
                derivativeValue = length > kPointEpsilon
                                      ? geometry::math::cross(*derivative, direction) / length
                                      : 0.0;
            } else if (const auto* circle = std::get_if<core::sketch::Circle2>(&other)) {
                const auto radial = geometry::math::subtract(*point, circle->center);
                const double distance = geometry::math::length(radial);
                derivativeValue = distance > kPointEpsilon
                                      ? geometry::math::dot(radial, *derivative) / distance
                                      : 0.0;
            } else if (const auto* arc = std::get_if<core::sketch::Arc2>(&other)) {
                const auto radial = geometry::math::subtract(*point, arc->center);
                const double distance = geometry::math::length(radial);
                derivativeValue = distance > kPointEpsilon
                                      ? geometry::math::dot(radial, *derivative) / distance
                                      : 0.0;
            }
            if (!std::isfinite(derivativeValue) || std::abs(derivativeValue) <= 1e-14) {
                break;
            }
            const double next = std::clamp(u - *value / derivativeValue, minU, maxU);
            if (std::abs(next - u) <= 1e-14) {
                break;
            }
            u = next;
        }
    }

    // Damped alternating projections are a robust fallback near singular or
    // tangent intersections where the Newton Jacobian is ill-conditioned.
    geometry::Vec2 current = approximate;
    for (int iteration = 0; iteration < 48; ++iteration) {
        const auto firstProjection = firstNurbs != nullptr
                                         ? util::nurbs::closestPoint(current, *firstNurbs)
                                         : util::closestPointOnGeometry(current, first.entity.geometry);
        if (!firstProjection) {
            return std::nullopt;
        }
        const auto secondProjection = secondNurbs != nullptr
                                          ? util::nurbs::closestPoint(*firstProjection, *secondNurbs)
                                          : util::closestPointOnGeometry(*firstProjection, second.entity.geometry);
        if (!secondProjection) {
            return std::nullopt;
        }
        const double gap = geometry::math::distance(*firstProjection, *secondProjection);
        const geometry::Vec2 midpoint = geometry::math::multiply(
            geometry::math::add(*firstProjection, *secondProjection), 0.5);
        if (gap <= tolerance) {
            return midpoint;
        }
        current = midpoint;
    }
    return std::nullopt;
}


std::vector<ActiveGeometry> collectAllGeometries(
    const SnapRequest& request, const core::sketch::Sketch& sketch) {
    std::vector<ActiveGeometry> result;
    auto entities = sketch.entities();
    if (!entities) {
        return result;
    }
    result.reserve(entities.value().size());
    for (const auto& entity : entities.value()) {
        const core::sketch::GeometryRef ref{entity.id, core::sketch::SubElement::Whole};
        if (util::isForbidden(ref, request.forbiddenObjects) || !isIntersectable(entity.geometry)) {
            continue;
        }
        result.push_back(ActiveGeometry{ref, entity});
    }
    return result;
}


void appendIntersectionCandidates(
    std::vector<SnapCandidate>& candidates,
    const SnapRequest& request,
    const app::SketchProjection& camera,
    const ActiveGeometry& first,
    const ActiveGeometry& second) {
    const auto intersections = intersectionPoints(first, second);

    for (const auto& intersection : intersections) {
        const geometry::Vec2 approximate = intersection;
        if (!geometry::math::isFinite(approximate)) {
            continue;
        }
        const auto refined = refineNurbsIntersection(approximate, first, second);
        if (!refined) {
            continue;
        }
        const geometry::Vec2 point = *refined;
        const double distance = util::distancePixels(camera, request.cursor, point);
        if (distance > kIntersectionTolerancePixels) {
            continue;
        }

        const bool duplicate = std::any_of(candidates.begin(), candidates.end(), [&](const auto& candidate) {
            if (candidate.result.pointSnap.kind != PointSnapTypes::Intersection) {
                return false;
            }
            return geometry::math::distance(util::toVec(candidate.result.point), point) <= kIntersectionMergeTolerance &&
                   ((candidate.result.pointSnap.firstObject == first.ref &&
                     candidate.result.pointSnap.secondObject == second.ref) ||
                    (candidate.result.pointSnap.firstObject == second.ref &&
                     candidate.result.pointSnap.secondObject == first.ref));
        });
        if (duplicate) {
            continue;
        }

        SnapCandidate candidate;
        candidate.result.empty = false;
        candidate.result.point = util::toPoint(point);
        util::setSnapObjects(candidate.result.pointSnap, PointSnapTypes::Intersection,
                             first.ref, second.ref);
        candidate.distancePixels = distance;
        candidate.priority = pointSnapPriority(PointSnapTypes::Intersection);
        candidates.push_back(std::move(candidate));
    }
}
}


std::vector<SnapCandidate> collect(
    const SnapRequest& request,
    const core::sketch::Sketch& sketch,
    const app::SketchProjection& camera,
    std::optional<core::sketch::GeometryRef> pickedObject) {
    std::vector<SnapCandidate> candidates;
    const auto active = collectAllGeometries(request, sketch);

    if (!pickedObject || pickedObject->sub != core::sketch::SubElement::Whole) {
        return candidates;
    }

    const auto picked = std::find_if(active.begin(), active.end(), [&](const auto& item) {
        return item.ref.entity == pickedObject->entity;
    });
    if (picked == active.end()) {
        return candidates;
    }

    for (const auto& other : active) {
        if (other.ref.entity != picked->ref.entity) {
            appendIntersectionCandidates(candidates, request, camera, *picked, other);
        }
    }

    return candidates;
}
}