#include "Alignment.h"

#include "CameraMetrics.h"
#include "NurbsGeometry.h"
#include "DirectionProjection.h"
#include "GeometryRefUtils.h"
#include "SketchGeometryProvider.h"
#include "SnapObjectUtils.h"
#include "SnapPolicy.h"
#include "geometry/primitives/ArcAlgorithms.h"
#include "geometry/primitives/SegmentAlgorithms.h"
#include "geometry/primitives/VectorMath.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>
#include <variant>

namespace snap::collectors::alignment {
namespace {
constexpr double kTolerancePixels = kDefaultSnapTolerances.pointCapturePixels;
constexpr double kEpsilon         = kDefaultSnapTolerances.directionVectorEpsilon;
constexpr double kWorldEpsilon    = kDefaultSnapTolerances.worldGeometryEpsilon;

bool onLineSegment(geometry::Vec2 point, const core::sketch::Line2& line) {
    const geometry::Vec2 axis = geometry::math::subtract(line.end, line.start);
    if (geometry::math::lengthSquared(axis) <= kEpsilon) {
        return false;
    }
    const auto projection = geometry::primitives::projectPointToLine(point, line);
    if (!projection) {
        return false;
    }
    return projection->parameter >= -kWorldEpsilon &&
           projection->parameter <= 1.0 + kWorldEpsilon &&
           geometry::math::distance(point, projection->point) <= kWorldEpsilon;
}

void appendRay(std::vector<SnapCandidate>& out, const SnapRequest&              request,
               const app::SketchProjection&     camera, geometry::Vec2               origin,
               geometry::Vec2              direction, core::sketch::GeometryRef ref,
               TypeRays                    type, const core::sketch::Line2*    sourceLine) {
    auto projection = util::projectCursorToDirection(request.cursor, origin, direction, true, camera);
    if (!projection || projection->distancePixels > kTolerancePixels) {
        return;
    }

    if (sourceLine != nullptr && type == TypeRays::ContinuationRay) {
        // A continuation ray exists only outside its source segment and keeps
        // the source line's direction.
        if (onLineSegment(projection->point, *sourceLine)) {
            return;
        }
        const geometry::Vec2 sourceAxis = geometry::math::subtract(sourceLine->end, sourceLine->start);
        const geometry::Vec2 guideAxis  = geometry::math::subtract(projection->point, origin);
        const double         scale      = geometry::math::length(sourceAxis) * geometry::math::length(guideAxis);
        if (scale <= kEpsilon || std::abs(geometry::math::cross(sourceAxis, guideAxis)) >
                                     kDefaultSnapTolerances.rayCollinearityEpsilon * scale) {
            return;
        }
    }

    SnapCandidate candidate;
    candidate.result.empty  = false;
    candidate.result.point  = util::toPoint(projection->point);
    geometry::Vec2 guideEnd = projection->point;
    if (geometry::math::lengthSquared(geometry::math::subtract(guideEnd, origin)) <= kEpsilon) {
        const double directionLength = geometry::math::length(direction);
        if (directionLength > kEpsilon) {
            guideEnd = geometry::math::add(origin, geometry::math::multiply(
                                               direction,
                                               (100.0 / camera.pixelsPerUnit()) / directionLength));
        }
    }
    candidate.participatingRays.push_back(RaySnap{type, ref, util::toLine(origin, guideEnd)});
    util::setSnapObjects(candidate.result.directionSnap, DirectionSnapTypes::None, ref);
    candidate.distancePixels = projection->distancePixels;
    candidate.priority       = raysSnapPriority(type);
    out.push_back(std::move(candidate));
}

void appendBidirectional(std::vector<SnapCandidate>& out, const SnapRequest&              request,
                         const app::SketchProjection&     camera, geometry::Vec2               origin,
                         geometry::Vec2              direction, core::sketch::GeometryRef ref,
                         TypeRays                    type, const core::sketch::Line2*    sourceLine = nullptr) {
    appendRay(out, request, camera, origin, direction, ref, type, sourceLine);
    appendRay(out, request, camera, origin, geometry::math::multiply(direction, -1.0),
              ref, type, sourceLine);
}

void appendAxes(std::vector<SnapCandidate>& out, const SnapRequest&              request,
                const app::SketchProjection&     camera, geometry::Vec2               origin,
                core::sketch::GeometryRef   ref) {
    appendBidirectional(out, request, camera, origin, {1.0, 0.0}, ref, TypeRays::HorizontalRay);
    appendBidirectional(out, request, camera, origin, {0.0, 1.0}, ref, TypeRays::VerticalRay);
}

void appendPerpendicular(std::vector<SnapCandidate>& out, const SnapRequest&              request,
                         const app::SketchProjection&     camera, geometry::Vec2               origin,
                         geometry::Vec2              perpendicular, core::sketch::GeometryRef ref) {
    appendBidirectional(out, request, camera, origin, perpendicular, ref, TypeRays::PerpendicularRay);
}

std::optional<geometry::Vec2> arcMidpointOnSweep(const core::sketch::Arc2& arc) {
    const auto radius = geometry::primitives::arcRadius(arc);
    if (!radius || *radius <= kEpsilon) {
        return std::nullopt;
    }

    const geometry::Vec2 chordMidpoint = geometry::math::multiply(
        geometry::math::add(arc.start, arc.end), 0.5);
    const geometry::Vec2 direction = geometry::math::subtract(chordMidpoint, arc.center);
    const double         length    = geometry::math::length(direction);
    if (length <= kEpsilon) {
        return std::nullopt;
    }

    const geometry::Vec2 unit = geometry::math::multiply(direction, 1.0 / length);
    const geometry::Vec2 first = geometry::math::add(
        arc.center, geometry::math::multiply(unit, *radius));
    if (geometry::primitives::isPointOnArc(first, arc, kWorldEpsilon, kWorldEpsilon)) {
        return first;
    }

    const geometry::Vec2 second = geometry::math::subtract(
        arc.center, geometry::math::multiply(unit, *radius));
    if (geometry::primitives::isPointOnArc(second, arc, kWorldEpsilon, kWorldEpsilon)) {
        return second;
    }
    return std::nullopt;
}

void appendCircleGuides(std::vector<SnapCandidate>& out, const SnapRequest&              request,
                        const app::SketchProjection&     camera, core::sketch::GeometryRef   ref,
                        const core::sketch::Circle2& circle) {
    const double radius = std::abs(circle.radius);
    if (!std::isfinite(radius) || radius <= kEpsilon) {
        return;
    }

    appendAxes(out, request, camera, circle.center, ref);

    const geometry::Vec2 cardinals[] = {
        {circle.center.x + radius, circle.center.y},
        {circle.center.x, circle.center.y + radius},
        {circle.center.x - radius, circle.center.y},
        {circle.center.x, circle.center.y - radius}
    };
    for (const auto& point : cardinals) {
        appendAxes(out, request, camera, point, ref);
    }
}

void appendArcGuides(std::vector<SnapCandidate>& out, const SnapRequest&              request,
                     const app::SketchProjection&     camera, core::sketch::GeometryRef   ref,
                     const core::sketch::Arc2&   arc) {
    const auto radius = geometry::primitives::arcRadius(arc);
    if (!radius || *radius <= kEpsilon) {
        return;
    }

    appendAxes(out, request, camera, arc.center, ref);

    const geometry::Vec2 cardinals[] = {
        {arc.center.x + *radius, arc.center.y},
        {arc.center.x, arc.center.y + *radius},
        {arc.center.x - *radius, arc.center.y},
        {arc.center.x, arc.center.y - *radius}
    };
    for (const auto& point : cardinals) {
        if (geometry::primitives::isPointOnArc(point, arc, kWorldEpsilon, kWorldEpsilon)) {
            appendAxes(out, request, camera, point, ref);
        }
    }

    appendAxes(out, request, camera, arc.start, ref);
    appendAxes(out, request, camera, arc.end, ref);

    if (const auto midpoint = arcMidpointOnSweep(arc)) {
        appendAxes(out, request, camera, *midpoint, ref);
    }
}

void appendLineContinuationRays(std::vector<SnapCandidate>& out, const SnapRequest& request,
                                const app::SketchProjection& camera, core::sketch::GeometryRef ref,
                                const core::sketch::Line2& line);

void appendLineGuides(std::vector<SnapCandidate>& out, const SnapRequest&              request,
                      const app::SketchProjection&     camera, core::sketch::GeometryRef   ref,
                      const core::sketch::Line2&  line) {
    const geometry::Vec2 axis = geometry::math::subtract(line.end, line.start);
    if (geometry::math::lengthSquared(axis) <= kEpsilon) {
        return;
    }

    const geometry::Vec2 perpendicular{-axis.y, axis.x};
    const geometry::Vec2 midpoint = geometry::math::multiply(
        geometry::math::add(line.start, line.end), 0.5);
    const bool horizontal = std::abs(axis.y) <= kEpsilon;
    const bool vertical = std::abs(axis.x) <= kEpsilon;
    const geometry::Vec2 origins[] = {line.start, line.end, midpoint};
    for (const auto& origin : origins) {
        if (!horizontal) {
            appendBidirectional(out, request, camera, origin, {1.0, 0.0}, ref, TypeRays::HorizontalRay);
        }
        if (!vertical) {
            appendBidirectional(out, request, camera, origin, {0.0, 1.0}, ref, TypeRays::VerticalRay);
        }
        appendPerpendicular(out, request, camera, origin, perpendicular, ref);
    }

    appendLineContinuationRays(out, request, camera, ref, line);
}

void appendLineContinuationRays(std::vector<SnapCandidate>& out, const SnapRequest& request,
                                const app::SketchProjection& camera, core::sketch::GeometryRef ref,
                                const core::sketch::Line2& line) {
    const geometry::Vec2 axis = geometry::math::subtract(line.end, line.start);
    if (geometry::math::lengthSquared(axis) <= kEpsilon) {
        return;
    }
    // Continuation rays are endpoint-only sources, including axis-aligned lines.
    appendRay(out, request, camera, line.start, geometry::math::multiply(axis, -1.0),
              ref, TypeRays::ContinuationRay, &line);
    appendRay(out, request, camera, line.end, axis,
              ref, TypeRays::ContinuationRay, &line);
}

bool sameSnap(const PointSnap& first, const PointSnap& second) {
    return first.kind == second.kind &&
           first.firstObject == second.firstObject &&
           first.secondObject == second.secondObject;
}

bool sameSnap(const DirectionSnap& first, const DirectionSnap& second) {
    return first.kind == second.kind && first.object == second.object;
}

bool sameGuideLine(const core::sketch::Line2& first, const core::sketch::Line2& second) {
    constexpr double epsilon = kDefaultSnapTolerances.worldGeometryEpsilon;
    if (geometry::math::distance(first.start, second.start) > epsilon) {
        return false;
    }

    const geometry::Vec2 firstDirection  = geometry::math::subtract(first.end, first.start);
    const geometry::Vec2 secondDirection = geometry::math::subtract(second.end, second.start);
    const double         firstLength     = geometry::math::length(firstDirection);
    const double         secondLength    = geometry::math::length(secondDirection);
    if (firstLength <= epsilon || secondLength <= epsilon) {
        return firstLength <= epsilon && secondLength <= epsilon &&
               geometry::math::distance(first.end, second.end) <= epsilon;
    }

    const double scale = firstLength * secondLength;
    return std::abs(geometry::math::cross(firstDirection, secondDirection)) <= epsilon * scale;
}

bool sameCandidate(const SnapCandidate& first, const SnapCandidate& second) {
    constexpr double epsilon = kDefaultSnapTolerances.worldGeometryEpsilon;
    if (geometry::math::distance(first.result.point.position, second.result.point.position) > epsilon ||
        !sameSnap(first.result.directionSnap, second.result.directionSnap) ||
        !sameSnap(first.result.pointSnap, second.result.pointSnap) ||
        first.participatingRays.size() != second.participatingRays.size()) {
        return false;
    }

    for (std::size_t index = 0; index < first.participatingRays.size(); ++index) {
        if (first.participatingRays[index].type != second.participatingRays[index].type ||
            first.participatingRays[index].sourceObject != second.participatingRays[index].sourceObject ||
            !sameGuideLine(first.participatingRays[index].ray, second.participatingRays[index].ray)) {
            return false;
        }
    }
    return true;
}

void removeDuplicateCandidates(std::vector<SnapCandidate>& candidates) {
    std::vector<SnapCandidate> unique;
    unique.reserve(candidates.size());

    for (auto& candidate : candidates) {
        const bool duplicate = std::any_of(unique.begin(), unique.end(), [&](const SnapCandidate& existing) {
            return sameCandidate(candidate, existing);
        });
        if (!duplicate) {
            unique.push_back(std::move(candidate));
        }
    }

    candidates = std::move(unique);
}
}  // namespace

std::vector<SnapCandidate> collect(const SnapRequest&          request,
                                   const core::sketch::Sketch& sketch, const app::SketchProjection& camera) {
    std::vector<SnapCandidate> candidates;
    for (const auto& ref : request.activeObjects) {
        if (util::isForbidden(ref, request.forbiddenObjects)) {
            continue;
        }
        auto geometry = util::geometryOf(sketch, ref);
        if (!geometry) {
            continue;
        }

        // Lines, circles and arcs have dedicated source rules. Standalone
        // points and curve control points use their point elements.
        if (const auto* line = std::get_if<core::sketch::Line2>(&*geometry)) {
            appendLineGuides(candidates, request, camera, ref, *line);
        } else if (const auto* circle = std::get_if<core::sketch::Circle2>(&*geometry)) {
            appendCircleGuides(candidates, request, camera, ref, *circle);
        } else if (const auto* arc = std::get_if<core::sketch::Arc2>(&*geometry)) {
            appendArcGuides(candidates, request, camera, ref, *arc);
        } else {
            // NURBS Classic rays originate at its control points. The curve's
            // evaluated domain endpoints are also ray origins, but remain
            // ordinary Snap-local positions (not Sketch sub-elements).
            if (const auto* nurbs = std::get_if<core::sketch::NurbsCurve2>(&*geometry);
                nurbs != nullptr && ref.sub == core::sketch::SubElement::Whole) {
                const auto samples = util::nurbs::adaptiveSamples(*nurbs, std::max(kWorldEpsilon * 8.0, 1e-6), 10);
                if (samples.size() >= 2) {
                    appendAxes(candidates, request, camera, samples.front().point, ref);
                    appendAxes(candidates, request, camera, samples.back().point, ref);
                }
            }
            for (const auto& element : util::pointElements(sketch, request.forbiddenObjects)) {
                if (element.ref.entity != ref.entity) {
                    continue;
                }
                if (ref.sub != core::sketch::SubElement::Whole &&
                    (element.ref.sub != ref.sub || element.ref.index != ref.index)) {
                    continue;
                }
                appendAxes(candidates, request, camera, element.position, ref);
            }
        }
    }

    // Continuation rays are generated only by appendLineGuides above, which
    // iterates request.activeObjects. Inactive lines never contribute rays.

    removeDuplicateCandidates(candidates);

    std::stable_sort(candidates.begin(), candidates.end(), [](const auto& a, const auto& b) {
        if (a.priority != b.priority) {
            return a.priority > b.priority;
        }
        return a.distancePixels < b.distancePixels;
    });
    return candidates;
}
} // namespace snap::collectors::alignment
