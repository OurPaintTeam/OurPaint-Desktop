#include "Direction.h"

#include "CameraMetrics.h"
#include "DirectionProjection.h"
#include "GeometryRefUtils.h"
#include "GeometryQueries.h"
#include "SketchGeometryProvider.h"
#include "SnapObjectUtils.h"
#include "SnapPolicy.h"
#include "geometry/primitives/SegmentAlgorithms.h"
#include "geometry/primitives/VectorMath.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>
#include <tuple>
#include <variant>
#include <vector>

namespace snap::collectors::direction {
namespace {
constexpr double kTolerancePixels         = kDefaultSnapTolerances.pointCapturePixels;
constexpr double kEpsilon                 = kDefaultSnapTolerances.directionVectorEpsilon;
constexpr double kWorldEpsilon            = kDefaultSnapTolerances.worldGeometryEpsilon;
constexpr double kAngularToleranceRadians =
    kDefaultSnapTolerances.angularToleranceDegrees * 0.017453292519943295;

// Parallel is not reported while both the line start and the cursor travel
// along the same outward continuation of the reference line.
bool followsLineExtension(geometry::Vec2          anchor, geometry::Vec2 cursor,
                          const core::sketch::Line2& line, const app::SketchProjection& camera) {
    const geometry::Vec2 axis = geometry::math::subtract(line.end, line.start);
    if (geometry::math::lengthSquared(axis) <= kEpsilon) {
        return false;
    }
    const auto anchorProjection = geometry::primitives::projectPointToLine(anchor, line);
    const auto cursorProjection = geometry::primitives::projectPointToLine(cursor, line);
    if (!anchorProjection || !cursorProjection) {
        return false;
    }

    const bool anchorOutside = anchorProjection->parameter < -kWorldEpsilon ||
                               anchorProjection->parameter > 1.0 + kWorldEpsilon;
    const bool cursorOutside = cursorProjection->parameter < -kWorldEpsilon ||
                               cursorProjection->parameter > 1.0 + kWorldEpsilon;
    if (!anchorOutside || !cursorOutside) {
        return false;
    }

    const bool sameOutwardRay = (anchorProjection->parameter < 0.0 && cursorProjection->parameter < 0.0) ||
                                (anchorProjection->parameter > 1.0 && cursorProjection->parameter > 1.0);
    return sameOutwardRay &&
           util::distancePixels(camera, anchor, anchorProjection->point) <= kTolerancePixels &&
           util::distancePixels(camera, cursor, cursorProjection->point) <= kTolerancePixels;
}

std::optional<geometry::Vec2> projectToSegmentIfNear(
    geometry::Vec2          point, const core::sketch::Line2& line,
    const app::SketchProjection& camera) {
    const geometry::Vec2 axis = geometry::math::subtract(line.end, line.start);
    if (geometry::math::lengthSquared(axis) <= kEpsilon) {
        return std::nullopt;
    }
    const auto projection = geometry::primitives::projectPointToLine(point, line);
    if (!projection || projection->parameter < -kWorldEpsilon ||
        projection->parameter > 1.0 + kWorldEpsilon) {
        return std::nullopt;
    }
    if (util::distancePixels(camera, point, projection->point) > kTolerancePixels) {
        return std::nullopt;
    }
    return projection->point;
}

void appendRayCandidate(std::vector<SnapCandidate>& out, const SnapRequest&       request,
                        const app::SketchProjection&     camera, geometry::Vec2        origin,
                        geometry::Vec2              direction, DirectionSnapTypes kind,
                        core::sketch::GeometryRef   ref, int                      priority, int sourcePriority = 0) {
    const auto anchor = constructionStartPoint(request);
    if (!anchor || util::distancePixels(camera, *anchor, request.cursor) <
                       kDefaultSnapTolerances.minimumLineEndPixels) {
        return;
    }

    const geometry::Vec2 cursorVector    = geometry::math::subtract(request.cursor, origin);
    const double         cursorLength    = geometry::math::length(cursorVector);
    const double         directionLength = geometry::math::length(direction);
    if (cursorLength <= kEpsilon || directionLength <= kEpsilon) {
        return;
    }
    const double cosine = geometry::math::dot(cursorVector, direction) / (cursorLength * directionLength);
    if (cosine < std::cos(kAngularToleranceRadians)) {
        return;
    }

    auto projection = util::projectCursorToDirection(request.cursor, origin, direction, true, camera);
    if (!projection || projection->distancePixels > kTolerancePixels) {
        return;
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
    util::setSnapObjects(candidate.result.directionSnap, kind, ref);
    // Direction SNAP is a strict parametric constraint: the source direction
    // is immutable and only the cursor parameter along it may change.
    candidate.directionalConstraints.push_back({origin, direction, true});
    candidate.distancePixels = projection->distancePixels;
    candidate.priority       = priority;
    candidate.sourcePriority = sourcePriority;
    out.push_back(std::move(candidate));
}

void appendBothDirections(std::vector<SnapCandidate>& out, const SnapRequest&       request,
                          const app::SketchProjection&     camera, geometry::Vec2        origin,
                          geometry::Vec2              direction, DirectionSnapTypes kind,
                          core::sketch::GeometryRef   ref, int                      priority, int sourcePriority = 0) {
    appendRayCandidate(out, request, camera, origin, direction, kind, ref, priority, sourcePriority);
    appendRayCandidate(out, request, camera, origin, geometry::math::multiply(direction, -1.0),
                       kind, ref, priority, sourcePriority);
}

void appendAxes(std::vector<SnapCandidate>& out, const SnapRequest& request,
                const app::SketchProjection&     camera, geometry::Vec2  origin,
                core::sketch::GeometryRef   ref, int                priority) {
    appendBothDirections(out, request, camera, origin, {1.0, 0.0},
                         DirectionSnapTypes::Horizontal, ref, priority);
    appendBothDirections(out, request, camera, origin, {0.0, 1.0},
                         DirectionSnapTypes::Vertical, ref, priority);
}

std::vector<std::tuple<core::sketch::GeometryRef, core::sketch::Line2, int>> collectRelevantLines(
    const SnapRequest&      request, const core::sketch::Sketch& sketch,
    const app::SketchProjection& camera,
    std::optional<core::sketch::GeometryRef> pickedObject) {
    std::vector<std::tuple<core::sketch::GeometryRef, core::sketch::Line2, int>> result;
    auto                                                                         allLines = sketch.lines();
    if (!allLines) {
        return result;
    }

    // Group 2: every line containing the already placed first point.
    auto containsAnchor = [&](const core::sketch::Line2& line) {
        if (!constructionStartPoint(request).has_value()) {
            return false;
        }
        return projectToSegmentIfNear((*constructionStartPoint(request)), line,
                                      camera).has_value();
    };

    for (const auto& entity : allLines.value()) {
        const core::sketch::GeometryRef ref{entity.id, core::sketch::SubElement::Whole};
        if (util::isForbidden(ref, request.forbiddenObjects)) {
            continue;
        }
        const auto* line = std::get_if<core::sketch::Line2>(&entity.geometry);
        if (line == nullptr) {
            continue;
        }

        // Group 1: the object under the cursor comes from the picker.
        const bool atCursor = pickedObject.has_value() && pickedObject->entity == ref.entity;
        // Group 2: the object under the line start point.
        const bool atFirstPoint = containsAnchor(*line);
        // Group 3: active objects.
        const bool isActive = std::any_of(request.activeObjects.begin(), request.activeObjects.end(),
                                          [&](const auto& activeRef) {
                                              return activeRef.entity == ref.entity &&
                                                     activeRef.sub == core::sketch::SubElement::Whole;
                                          });
        if (!atCursor && !atFirstPoint && !isActive) {
            continue;
        }

        const int sourcePriority = atCursor ? 3 : (atFirstPoint ? 2 : 1);
        auto      existing       = std::find_if(result.begin(), result.end(), [&](const auto& item) {
            return std::get<0>(item).entity == ref.entity;
        });
        if (existing == result.end()) {
            result.emplace_back(ref, *line, sourcePriority);
        } else if (sourcePriority > std::get<2>(*existing)) {
            std::get<2>(*existing) = sourcePriority;
        }
    }
    return result;
}

} // namespace

std::vector<SnapCandidate> collect(const SnapRequest&          request,
                                   const core::sketch::Sketch& sketch, const app::SketchProjection& camera,
                                   std::optional<core::sketch::GeometryRef> pickedObject) {
    std::vector<SnapCandidate> candidates;
    const bool                 secondPoint = request.drawState == DrawState::End && !!constructionStartPoint(request).has_value();
    const geometry::Vec2       anchor      = secondPoint
                                      ? (*constructionStartPoint(request))
                                      : geometry::Vec2{};
    const core::sketch::GeometryRef noObject{
            core::sketch::EntityId{0}, core::sketch::SubElement::Whole
        };

    if (secondPoint) {
        // H/V constrain the new segment itself, so their origin is Line Start only.
        appendAxes(candidates, request, camera, anchor, noObject,
                   directionSnapPriority(DirectionSnapTypes::Horizontal));
    }

    const auto lines = collectRelevantLines(request, sketch, camera, pickedObject);
    for (const auto& [ref, line, sourcePriority] : lines) {
        const geometry::Vec2 axis = geometry::math::subtract(line.end, line.start);
        if (geometry::math::lengthSquared(axis) <= kEpsilon || !secondPoint) {
            continue;
        }
        const geometry::Vec2 perpendicular{-axis.y, axis.x};
        const int            parallelPriority      = directionSnapPriority(DirectionSnapTypes::Parallel);
        const int            perpendicularPriority = directionSnapPriority(DirectionSnapTypes::Perpendicular);

        // Moving along the same continuation ray is reported by the alignment
        // rays, not as Parallel. The perpendicular relation remains valid.
        if (!followsLineExtension(anchor, request.cursor, line, camera)) {
            appendRayCandidate(candidates, request, camera, anchor, axis,
                               DirectionSnapTypes::Parallel, ref, parallelPriority, sourcePriority);
            appendRayCandidate(candidates, request, camera, anchor,
                               geometry::math::multiply(axis, -1.0), DirectionSnapTypes::Parallel,
                               ref, parallelPriority, sourcePriority);
        }
        appendRayCandidate(candidates, request, camera, anchor, perpendicular,
                           DirectionSnapTypes::Perpendicular, ref, perpendicularPriority, sourcePriority);
        appendRayCandidate(candidates, request, camera, anchor,
                           geometry::math::multiply(perpendicular, -1.0),
                           DirectionSnapTypes::Perpendicular, ref, perpendicularPriority, sourcePriority);
    }

    // Point and circle center/cardinal alignments are supplied by alignment collector.
    // They must not independently generate H/V direction constraints.
    std::stable_sort(candidates.begin(), candidates.end(), [](const auto& a, const auto& b) {
        if (a.sourcePriority != b.sourcePriority) {
            return a.sourcePriority > b.sourcePriority;
        }
        if (a.priority != b.priority) {
            return a.priority > b.priority;
        }
        return a.distancePixels < b.distancePixels;
    });
    return candidates;
}
} // namespace snap::collectors::direction
