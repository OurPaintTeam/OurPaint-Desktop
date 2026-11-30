#include "Direction.h"

#include "CameraMetrics.h"
#include "DirectionProjection.h"
#include "GeometryRefUtils.h"
#include "GeometryQueries.h"
#include "SketchGeometryProvider.h"
#include "SnapObjectUtils.h"
#include "geometry/primitives/SegmentAlgorithms.h"
#include "geometry/primitives/VectorMath.h"
#include "geometry/intersections/IntersectionDispatcher.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>
#include <tuple>
#include <variant>
#include <vector>

namespace snap::collectors::direction
{
    namespace
    {
        constexpr double kTolerancePixels = 12.0;
        constexpr double kEpsilon = 1e-12;
        constexpr double kWorldEpsilon = 1e-8;
        constexpr double kAngularToleranceRadians = 0.2617993877991494; // 15 degrees

        bool samePoint(geometry::Vec2 a, geometry::Vec2 b)
        {
            return geometry::math::distance(a, b) <= kWorldEpsilon;
        }

        bool sharesEndpoint(const core::sketch::Line2& a, const core::sketch::Line2& b)
        {
            return samePoint(a.start, b.start) || samePoint(a.start, b.end) ||
                samePoint(a.end, b.start) || samePoint(a.end, b.end);
        }

        bool onLineExtension(geometry::Vec2 point, const core::sketch::Line2& line,
                             const render::Camera2D& camera)
        {
            const geometry::Vec2 axis = geometry::math::subtract(line.end, line.start);
            if (geometry::math::lengthSquared(axis) <= kEpsilon)
            {
                return false;
            }
            const auto projection = geometry::primitives::projectPointToLine(point, line);
            if (!projection)
            {
                return false;
            }
            return (projection->parameter < -kWorldEpsilon || projection->parameter > 1.0 + kWorldEpsilon) &&
                util::distancePixels(camera, point, projection->point) <= kTolerancePixels;
        }

        std::optional<geometry::Vec2> projectToSegmentIfNear(
            geometry::Vec2 point, const core::sketch::Line2& line,
            const render::Camera2D& camera)
        {
            const geometry::Vec2 axis = geometry::math::subtract(line.end, line.start);
            if (geometry::math::lengthSquared(axis) <= kEpsilon)
            {
                return std::nullopt;
            }
            const auto projection = geometry::primitives::projectPointToLine(point, line);
            if (!projection || projection->parameter < -kWorldEpsilon ||
                projection->parameter > 1.0 + kWorldEpsilon)
            {
                return std::nullopt;
            }
            if (util::distancePixels(camera, point, projection->point) > kTolerancePixels)
            {
                return std::nullopt;
            }
            return projection->point;
        }

        void appendRayCandidate(std::vector<SnapCandidate>& out, const SnapRequest& request,
                                const render::Camera2D& camera, geometry::Vec2 origin,
                                geometry::Vec2 direction, DirectionSnapTypes kind,
                                core::sketch::GeometryRef ref, int priority)
        {
            const geometry::Vec2 cursorVector = geometry::math::subtract(request.cursor, origin);
            const double cursorLength = geometry::math::length(cursorVector);
            const double directionLength = geometry::math::length(direction);
            // Direction constraints are unstable at the anchor and are disabled within
            // the same screen-space capture radius used by the rest of Snap.
            if (util::distancePixels(camera, origin, request.cursor) <= kTolerancePixels ||
                cursorLength <= kEpsilon || directionLength <= kEpsilon)
            {
                return;
            }
            const double cosine = geometry::math::dot(cursorVector, direction) / (cursorLength * directionLength);
            if (cosine < std::cos(kAngularToleranceRadians))
            {
                return;
            }

            auto projection = util::projectCursorToDirection(request.cursor, origin, direction, true, camera);
            if (!projection || projection->distancePixels > kTolerancePixels)
            {
                return;
            }

            SnapCandidate candidate;
            candidate.result.empty = false;
            candidate.result.point = util::toPoint(projection->point);
            geometry::Vec2 guideEnd = projection->point;
            if (geometry::math::lengthSquared(geometry::math::subtract(guideEnd, origin)) <= kEpsilon)
            {
                const double directionLength = geometry::math::length(direction);
                if (directionLength > kEpsilon)
                {
                    guideEnd = geometry::math::add(origin, geometry::math::multiply(
                                                       direction,
                                                       camera.screenLogicalToWorld(100.0) / directionLength));
                }
            }
            util::setSnapObjects(candidate.result.directionSnap, kind, ref);
            // Direction SNAP is a strict parametric constraint: the source direction
            // is immutable and only the cursor parameter along it may change.
            candidate.directionalConstraints.push_back({origin, direction, true});
            candidate.distancePixels = projection->distancePixels;
            candidate.priority = priority;
            out.push_back(std::move(candidate));
        }

        void appendBothDirections(std::vector<SnapCandidate>& out, const SnapRequest& request,
                                  const render::Camera2D& camera, geometry::Vec2 origin,
                                  geometry::Vec2 direction, DirectionSnapTypes kind,
                                  core::sketch::GeometryRef ref, int priority)
        {
            appendRayCandidate(out, request, camera, origin, direction, kind, ref, priority);
            appendRayCandidate(out, request, camera, origin, geometry::math::multiply(direction, -1.0),
                               kind, ref, priority);
        }

        void appendAxes(std::vector<SnapCandidate>& out, const SnapRequest& request,
                        const render::Camera2D& camera, geometry::Vec2 origin,
                        core::sketch::GeometryRef ref, int priority)
        {
            appendBothDirections(out, request, camera, origin, {1.0, 0.0},
                                 DirectionSnapTypes::Horizontal, ref, priority);
            appendBothDirections(out, request, camera, origin, {0.0, 1.0},
                                 DirectionSnapTypes::Vertical, ref, priority + 1);
        }

        std::vector<std::tuple<core::sketch::GeometryRef, core::sketch::Line2, int>> collectRelevantLines(
            const SnapRequest& request, const core::sketch::Sketch& sketch,
            const render::Camera2D& camera)
        {
            std::vector<std::tuple<core::sketch::GeometryRef, core::sketch::Line2, int>> result;
            auto allLines = sketch.lines();
            if (!allLines)
            {
                return result;
            }

            std::vector<core::sketch::Line2> activeLines;
            for (const auto& ref : request.activeObjects)
            {
                if (ref.sub != core::sketch::SubElement::Whole ||
                    util::isForbidden(ref, request.forbiddenObjects))
                {
                    continue;
                }
                auto geometry = util::geometryOf(sketch, ref);
                if (geometry)
                {
                    if (const auto* line = std::get_if<core::sketch::Line2>(&*geometry))
                    {
                        activeLines.push_back(*line);
                    }
                }
            }

            // First collect every line containing the already placed first point.
            // This is intentionally independent of selection/active state: the first
            // point may have been placed on a body, midpoint, endpoint, or any point
            // along an otherwise inactive line.
            auto containsAnchor = [&](const core::sketch::Line2& line)
            {
                if (request.anchors.empty())
                {
                    return false;
                }
                return projectToSegmentIfNear(util::toVec(request.anchors.front().position), line,
                                              camera).has_value();
            };

            for (const auto& entity : allLines.value())
            {
                const core::sketch::GeometryRef ref{entity.id, core::sketch::SubElement::Whole};
                if (util::isForbidden(ref, request.forbiddenObjects))
                {
                    continue;
                }
                const auto* line = std::get_if<core::sketch::Line2>(&entity.geometry);
                if (line == nullptr)
                {
                    continue;
                }
                const bool atFirstPoint = containsAnchor(*line);
                const bool atCursor = projectToSegmentIfNear(request.cursor, *line, camera).has_value();
                bool connected = false;
                for (const auto& active : activeLines)
                {
                    if (sharesEndpoint(*line, active))
                    {
                        connected = true;
                        break;
                    }
                }
                const bool isActive = std::any_of(request.activeObjects.begin(), request.activeObjects.end(),
                                                  [&](const auto& activeRef)
                                                  {
                                                      return activeRef.entity == ref.entity &&
                                                          activeRef.sub == core::sketch::SubElement::Whole;
                                                  });
                if (atCursor || atFirstPoint || isActive || connected)
                {
                    const int sourcePriority = atCursor ? 3 : (atFirstPoint ? 2 : 1);
                    auto existing = std::find_if(result.begin(), result.end(), [&](const auto& item)
                    {
                        return std::get<0>(item).entity == ref.entity;
                    });
                    if (existing == result.end())
                    {
                        result.emplace_back(ref, *line, sourcePriority);
                    }
                    else if (sourcePriority > std::get<2>(*existing))
                    {
                        std::get<2>(*existing) = sourcePriority;
                    }
                }
            }
            return result;
        }

        void appendDirectionCoincidences(
            std::vector<SnapCandidate>& candidates,
            const SnapRequest& request,
            const core::sketch::Sketch& sketch,
            const render::Camera2D& camera)
        {
            if (request.anchors.empty())
            {
                return;
            }

            const geometry::Vec2 anchor = util::toVec(request.anchors.front().position);
            const auto entities = sketch.entities();
            if (!entities)
            {
                return;
            }

            const std::vector<SnapCandidate> directionCandidates = candidates;
            for (const auto& directionCandidate : directionCandidates)
            {
                if (directionCandidate.result.directionSnap.kind == DirectionSnapTypes::None)
                {
                    continue;
                }

                const geometry::Vec2 directionPoint = util::toVec(directionCandidate.result.point);
                if (geometry::math::distance(anchor, directionPoint) <= kEpsilon)
                {
                    continue;
                }
                const core::sketch::Line2 guide{anchor, directionPoint};

                for (const auto& entity : entities.value())
                {
                    const core::sketch::GeometryRef ref{entity.id, core::sketch::SubElement::Whole};
                    if (util::isForbidden(ref, request.forbiddenObjects))
                    {
                        continue;
                    }

                    const auto bodyPoint = util::closestPointOnGeometry(request.cursor, entity.geometry);
                    if (!bodyPoint || util::distancePixels(camera, request.cursor, *bodyPoint) > kTolerancePixels)
                    {
                        continue;
                    }

                    geometry::IntersectionOptions options;
                    options.lineAsSegment = false;
                    const auto intersections = std::visit(
                        [&](const auto& geometryValue)
                        {
                            using GeometryType = std::decay_t<decltype(geometryValue)>;
                            if constexpr (std::is_same_v<GeometryType, core::sketch::Line2> ||
                                std::is_same_v<GeometryType, core::sketch::Circle2> ||
                                std::is_same_v<GeometryType, core::sketch::Arc2>)
                            {
                                return geometry::intersections::intersect(guide, geometryValue, options);
                            }
                            else
                            {
                                return decltype(geometry::intersections::intersect(
                                    guide, core::sketch::Line2{}, options)){};
                            }
                        },
                        entity.geometry);

                    for (const auto& intersection : intersections)
                    {
                        const geometry::Vec2 point = intersection.position;
                        if (!geometry::math::isFinite(point) ||
                            util::distancePixels(camera, request.cursor, point) > kTolerancePixels ||
                            util::distancePixels(camera, directionPoint, point) > kTolerancePixels)
                        {
                            continue;
                        }

                        const auto projection = geometry::primitives::projectPointToLine(point, guide);
                        const auto pointOnBody = util::closestPointOnGeometry(point, entity.geometry);
                        if (!projection || projection->parameter < -kWorldEpsilon || !pointOnBody ||
                            geometry::math::distance(*pointOnBody, point) > kWorldEpsilon)
                        {
                            continue;
                        }

                        const bool duplicate = std::any_of(candidates.begin(), candidates.end(),
                                                           [&](const auto& candidate)
                                                           {
                                                               return candidate.result.pointSnap.kind ==
                                                                   PointSnapTypes::Coincident &&
                                                                   candidate.result.pointSnap.firstObject == ref &&
                                                                   candidate.result.directionSnap.kind ==
                                                                   directionCandidate.result.directionSnap.kind &&
                                                                   candidate.result.directionSnap.object ==
                                                                   directionCandidate.result.directionSnap.object &&
                                                                   geometry::math::distance(
                                                                       util::toVec(candidate.result.point),
                                                                       point) <= kWorldEpsilon;
                                                           });
                        if (duplicate)
                        {
                            continue;
                        }

                        SnapCandidate combined;
                        combined.result.empty = false;
                        combined.result.point = util::toPoint(point);
                        util::setSnapObjects(combined.result.pointSnap, PointSnapTypes::Coincident, ref);
                        combined.result.directionSnap = directionCandidate.result.directionSnap;
                        combined.distancePixels = util::distancePixels(camera, request.cursor, point);
                        combined.priority = 150;
                        candidates.push_back(std::move(combined));
                    }
                }
            }
        }
    } // namespace

    std::vector<SnapCandidate> collect(const SnapRequest& request,
                                       const core::sketch::Sketch& sketch, const render::Camera2D& camera)
    {
        std::vector<SnapCandidate> candidates;
        const bool secondPoint = request.drawState == DrawState::End && !request.anchors.empty();
        const geometry::Vec2 anchor = secondPoint ? util::toVec(request.anchors.front().position) : geometry::Vec2{};
        const core::sketch::GeometryRef noObject{
            core::sketch::EntityId{0}, core::sketch::SubElement::Whole
        };

        if (secondPoint)
        {
            // H/V constrain the new segment itself, so their origin is Line Start only.
            appendAxes(candidates, request, camera, anchor, noObject, 25);
        }

        const auto lines = collectRelevantLines(request, sketch, camera);
        for (const auto& [ref, line, sourcePriority] : lines)
        {
            const geometry::Vec2 axis = geometry::math::subtract(line.end, line.start);
            if (geometry::math::lengthSquared(axis) <= kEpsilon || !secondPoint)
            {
                continue;
            }
            const geometry::Vec2 perpendicular{-axis.y, axis.x};
            const int relationPriority = 90 + sourcePriority * 100;

            // If Line Start already lies on this line's extension, the relation is
            // AlignmentCoincident. Do not additionally label the same continuation
            // as Parallel (which would create a redundant/incorrect constraint).
            if (onLineExtension(anchor, line, camera))
            {
                continue;
            }

            // A direction relation is always measured from the actual Line Start.
            // Endpoints and midpoints of the reference line are Alignment origins;
            // they must not create additional Parallel/Perpendicular rays.
            appendRayCandidate(candidates, request, camera, anchor, axis,
                               DirectionSnapTypes::Parallel, ref, relationPriority);
            appendRayCandidate(candidates, request, camera, anchor,
                               geometry::math::multiply(axis, -1.0), DirectionSnapTypes::Parallel,
                               ref, relationPriority);
            appendRayCandidate(candidates, request, camera, anchor, perpendicular,
                               DirectionSnapTypes::Perpendicular, ref, relationPriority);
            appendRayCandidate(candidates, request, camera, anchor,
                               geometry::math::multiply(perpendicular, -1.0),
                               DirectionSnapTypes::Perpendicular, ref, relationPriority);
        }

        // Point and circle center/cardinal alignments are supplied by alignment collector.
        // They must not independently generate H/V direction constraints.
        appendDirectionCoincidences(candidates, request, sketch, camera);

        std::stable_sort(candidates.begin(), candidates.end(), [](const auto& a, const auto& b)
        {
            if (a.priority != b.priority)
            {
                return a.priority > b.priority;
            }
            return a.distancePixels < b.distancePixels;
        });
        return candidates;
    }
} // namespace snap::collectors::direction
