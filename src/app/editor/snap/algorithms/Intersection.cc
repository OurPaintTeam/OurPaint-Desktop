#include "CameraMetrics.h"
#include "GeometryRefUtils.h"
#include "SketchGeometryProvider.h"
#include "SnapObjectUtils.h"
#include "geometry/primitives/VectorMath.h"

#include <algorithm>
#include <cmath>
#include <type_traits>
#include <variant>

#include "geometry/intersections/IntersectionDispatcher.h"

namespace snap::collectors::intersection
{
    namespace
    {
        constexpr double kIntersectionTolerancePixels = 12.0;
        constexpr double kPointEpsilon = 1e-8;

        struct ActiveGeometry
        {
            core::sketch::GeometryRef ref;
            core::sketch::SketchEntity entity;
        };

        bool isIntersectable(const core::sketch::SketchGeometry& geometry)
        {
            return std::visit([](const auto& value)
            {
                using T = std::decay_t<decltype(value)>;
                return std::is_same_v<T, core::sketch::Line2> ||
                    std::is_same_v<T, core::sketch::Circle2> ||
                    std::is_same_v<T, core::sketch::Arc2>;
            }, geometry);
        }

        std::vector<ActiveGeometry> collectAllGeometries(
            const SnapRequest& request, const core::sketch::Sketch& sketch)
        {
            std::vector<ActiveGeometry> result;
            auto entities = sketch.entities();
            if (!entities)
            {
                return result;
            }
            result.reserve(entities.value().size());
            for (const auto& entity : entities.value())
            {
                const core::sketch::GeometryRef ref{entity.id, core::sketch::SubElement::Whole};
                if (util::isForbidden(ref, request.forbiddenObjects) || !isIntersectable(entity.geometry))
                {
                    continue;
                }
                result.push_back(ActiveGeometry{ref, entity});
            }
            return result;
        }

        void appendIntersectionCandidates(
            std::vector<SnapCandidate>& candidates,
            const SnapRequest& request,
            const render::Camera2D& camera,
            const ActiveGeometry& first,
            const ActiveGeometry& second)
        {
            geometry::IntersectionOptions options;
            options.lineAsSegment = true;
            const auto intersections = geometry::intersections::intersectGeometries(
                first.entity, second.entity, options);

            for (const auto& intersection : intersections)
            {
                const geometry::Vec2 point = intersection.position;
                if (!geometry::math::isFinite(point))
                {
                    continue;
                }
                const double distance = util::distancePixels(camera, request.cursor, point);
                if (distance > kIntersectionTolerancePixels)
                {
                    continue;
                }

                const bool duplicate = std::any_of(candidates.begin(), candidates.end(), [&](const auto& candidate)
                {
                    if (candidate.result.pointSnap.kind != PointSnapTypes::Intersection)
                    {
                        return false;
                    }
                    return geometry::math::distance(util::toVec(candidate.result.point), point) <= kPointEpsilon &&
                    ((candidate.result.pointSnap.firstObject == first.ref &&
                            candidate.result.pointSnap.secondObject == second.ref) ||
                        (candidate.result.pointSnap.firstObject == second.ref &&
                            candidate.result.pointSnap.secondObject == first.ref));
                });
                if (duplicate)
                {
                    continue;
                }

                SnapCandidate candidate;
                candidate.result.empty = false;
                candidate.result.point = util::toPoint(point);
                util::setSnapObjects(candidate.result.pointSnap, PointSnapTypes::Intersection,
                                     first.ref, second.ref);
                candidate.distancePixels = distance;
                candidate.priority = 300;
                candidates.push_back(std::move(candidate));
            }
        }
    }

    std::vector<SnapCandidate> collect(
        const SnapRequest& request,
        const core::sketch::Sketch& sketch,
        const render::Camera2D& camera)
    {
        std::vector<SnapCandidate> candidates;
        const auto active = collectAllGeometries(request, sketch);

        for (std::size_t i = 0; i < active.size(); ++i)
        {
            for (std::size_t j = i + 1; j < active.size(); ++j)
            {
                appendIntersectionCandidates(candidates, request, camera, active[i], active[j]);
            }
        }

        return candidates;
    }
}
