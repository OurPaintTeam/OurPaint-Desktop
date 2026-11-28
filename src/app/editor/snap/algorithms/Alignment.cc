#include "CameraMetrics.h"
#include "DirectionProjection.h"
#include "GeometryRefUtils.h"
#include "SketchGeometryProvider.h"
#include "SnapObjectUtils.h"
#include "geometry/primitives/VectorMath.h"
#include "geometry/primitives/SegmentAlgorithms.h"

#include <algorithm>
#include <cmath>
#include <variant>

namespace snap::collectors::alignment {
namespace {
constexpr double kTolerancePixels = 14.0;
constexpr double kEpsilon = 1e-12;
constexpr double kWorldEpsilon = 1e-8;

bool onLineExtension(geometry::Vec2 point, const core::sketch::Line2& line) {
    const geometry::Vec2 axis = geometry::math::subtract(line.end, line.start);
    if (geometry::math::lengthSquared(axis) <= kEpsilon) {
        return false;
    }
    const auto projection = geometry::primitives::projectPointToLine(point, line);
    if (!projection) {
        return false;
    }
    return (projection->parameter < -kWorldEpsilon || projection->parameter > 1.0 + kWorldEpsilon) &&
           geometry::math::distance(point, projection->point) <= kWorldEpsilon;
}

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


void appendRay(std::vector<SnapCandidate>& out, const SnapRequest& request,
               const render::Camera2D& camera, geometry::Vec2 origin,
               geometry::Vec2 direction, core::sketch::GeometryRef ref,
               const core::sketch::Line2* sourceLine, int priority) {
    auto projection = util::projectCursorToDirection(request.cursor, origin, direction, true, camera);
    if (!projection || projection->distancePixels > kTolerancePixels) {
        return;
    }

    if (sourceLine != nullptr && onLineSegment(projection->point, *sourceLine)) {
        return;
    }
    // AlignmentCoincident describes continuation of the source segment itself.
    // A perpendicular / horizontal / vertical guide may cross the source line's
    // extension, but that does not make the guide an extension of that segment.
    bool continuation = false;
    if (sourceLine != nullptr) {
        const geometry::Vec2 sourceAxis = geometry::math::subtract(sourceLine->end, sourceLine->start);
        const geometry::Vec2 guideAxis = geometry::math::subtract(projection->point, origin);
        const double scale = geometry::math::length(sourceAxis) * geometry::math::length(guideAxis);
        const bool collinear = scale > kEpsilon &&
            std::abs(geometry::math::cross(sourceAxis, guideAxis)) <= 1e-8 * scale;
        continuation = collinear && onLineExtension(projection->point, *sourceLine);
    }

    SnapCandidate candidate;
    candidate.result.empty = false;
    candidate.result.point = util::toPoint(projection->point);
    geometry::Vec2 guideEnd = projection->point;
    if (geometry::math::lengthSquared(geometry::math::subtract(guideEnd, origin)) <= kEpsilon) {
        const double directionLength = geometry::math::length(direction);
        if (directionLength > kEpsilon) {
            guideEnd = geometry::math::add(origin, geometry::math::multiply(
                direction, camera.screenLogicalToWorld(100.0) / directionLength));
        }
    }
    candidate.result.guides.push_back(util::toLine(origin, guideEnd));
    util::setSnapObjects(candidate.result.firstSnap,
                         continuation ? SnapKind::AlignmentCoincident : SnapKind::Alignment,
                         ref);
    candidate.distancePixels = projection->distancePixels;
    candidate.priority = priority;
    out.push_back(std::move(candidate));
}

void appendFiniteGuide(std::vector<SnapCandidate>& out, const SnapRequest& request,
                       const render::Camera2D& camera, geometry::Vec2 origin,
                       geometry::Vec2 direction, double maxLength,
                       core::sketch::GeometryRef ref) {
    auto projection = util::projectCursorToDirection(request.cursor, origin, direction, true, camera);
    if (!projection || projection->distancePixels > kTolerancePixels ||
        projection->parameter > maxLength + kWorldEpsilon) {
        return;
    }
    SnapCandidate candidate;
    candidate.result.empty = false;
    candidate.result.point = util::toPoint(projection->point);
    candidate.result.guides.push_back(util::toLine(origin, projection->point));
    util::setSnapObjects(candidate.result.firstSnap, SnapKind::Alignment, ref);
    candidate.distancePixels = projection->distancePixels;
    candidate.priority = 65;
    out.push_back(std::move(candidate));
}

void appendBidirectional(std::vector<SnapCandidate>& out, const SnapRequest& request,
                         const render::Camera2D& camera, geometry::Vec2 origin,
                         geometry::Vec2 direction, core::sketch::GeometryRef ref,
                         const core::sketch::Line2* sourceLine, int priority) {
    appendRay(out, request, camera, origin, direction, ref, sourceLine, priority);
    appendRay(out, request, camera, origin, geometry::math::multiply(direction, -1.0),
              ref, sourceLine, priority);
}


bool sameSnap(const SnapResult::Snap& first, const SnapResult::Snap& second)
{
    return first.kind == second.kind &&
           first.firstObject == second.firstObject &&
           first.secondObject == second.secondObject;
}

bool sameGuideLine(const core::sketch::Line2& first, const core::sketch::Line2& second)
{
    constexpr double epsilon = 1e-8;
    if (geometry::math::distance(first.start, second.start) > epsilon) {
        return false;
    }

    const geometry::Vec2 firstDirection = geometry::math::subtract(first.end, first.start);
    const geometry::Vec2 secondDirection = geometry::math::subtract(second.end, second.start);
    const double firstLength = geometry::math::length(firstDirection);
    const double secondLength = geometry::math::length(secondDirection);
    if (firstLength <= epsilon || secondLength <= epsilon) {
        return firstLength <= epsilon && secondLength <= epsilon &&
               geometry::math::distance(first.end, second.end) <= epsilon;
    }

    const double scale = firstLength * secondLength;
    return std::abs(geometry::math::cross(firstDirection, secondDirection)) <= epsilon * scale;
}

bool sameCandidate(const SnapCandidate& first, const SnapCandidate& second)
{
    constexpr double epsilon = 1e-8;
    if (geometry::math::distance(first.result.point.position, second.result.point.position) > epsilon ||
        !sameSnap(first.result.firstSnap, second.result.firstSnap) ||
        !sameSnap(first.result.secondSnap, second.result.secondSnap) ||
        first.result.guides.size() != second.result.guides.size()) {
        return false;
    }

    for (std::size_t index = 0; index < first.result.guides.size(); ++index) {
        if (!sameGuideLine(first.result.guides[index], second.result.guides[index])) {
            return false;
        }
    }
    return true;
}

void removeDuplicateCandidates(std::vector<SnapCandidate>& candidates)
{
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

}

std::vector<SnapCandidate> collect(const SnapRequest& request,
    const core::sketch::Sketch& sketch, const render::Camera2D& camera) {
    std::vector<SnapCandidate> candidates;
    for (const auto& ref : request.activeObjects) {
        if (util::isForbidden(ref, request.forbiddenObjects)) {
            continue;
        }
        auto geometry = util::geometryOf(sketch, ref);
        if (!geometry) {
            continue;
        }

        // Every active point-element (standalone point, arc endpoint, circle/arc
        // center) is an alignment origin, not only standalone Point geometry.
        for (const auto& element : util::pointElements(sketch, request.forbiddenObjects)) {
            if (element.ref.entity != ref.entity) {
                continue;
            }
            if (ref.sub != core::sketch::SubElement::Whole && element.ref.sub != ref.sub) {
                continue;
            }
            appendBidirectional(candidates, request, camera, element.position,
                                {1.0, 0.0}, ref, nullptr, 55);
            appendBidirectional(candidates, request, camera, element.position,
                                {0.0, 1.0}, ref, nullptr, 55);
        }

        if (const auto* circle = std::get_if<core::sketch::Circle2>(&*geometry)) {
            const double r = std::abs(circle->radius);
            if (r > kEpsilon) {
                const auto c = circle->center;
                // Axis-aligned square around the circle. From each cardinal
                // point, draw only the two perpendicular half-edges to corners.
                const geometry::Vec2 right{c.x + r, c.y}, left{c.x - r, c.y};
                const geometry::Vec2 top{c.x, c.y + r}, bottom{c.x, c.y - r};
                appendFiniteGuide(candidates, request, camera, right, {0.0, 1.0}, r, ref);
                appendFiniteGuide(candidates, request, camera, right, {0.0, -1.0}, r, ref);
                appendFiniteGuide(candidates, request, camera, left, {0.0, 1.0}, r, ref);
                appendFiniteGuide(candidates, request, camera, left, {0.0, -1.0}, r, ref);
                appendFiniteGuide(candidates, request, camera, top, {1.0, 0.0}, r, ref);
                appendFiniteGuide(candidates, request, camera, top, {-1.0, 0.0}, r, ref);
                appendFiniteGuide(candidates, request, camera, bottom, {1.0, 0.0}, r, ref);
                appendFiniteGuide(candidates, request, camera, bottom, {-1.0, 0.0}, r, ref);
            }
        }

        if (const auto* line = std::get_if<core::sketch::Line2>(&*geometry)) {
            const geometry::Vec2 axis = geometry::math::subtract(line->end, line->start);
            if (geometry::math::lengthSquared(axis) <= kEpsilon) {
                continue;
            }
            const geometry::Vec2 perpendicular{-axis.y, axis.x};
            const geometry::Vec2 midpoint = geometry::math::multiply(geometry::math::add(line->start, line->end), 0.5);
            const geometry::Vec2 origins[] = {line->start, line->end, midpoint};
            for (const auto& origin : origins) {
                appendBidirectional(candidates, request, camera, origin, axis,
                                    ref, line, 60);
                appendBidirectional(candidates, request, camera, origin, perpendicular,
                                    ref, line, 60);
                appendBidirectional(candidates, request, camera, origin, {1.0, 0.0},
                                    ref, line, 60);
                appendBidirectional(candidates, request, camera, origin, {0.0, 1.0},
                                    ref, line, 60);
            }
        }
    }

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
