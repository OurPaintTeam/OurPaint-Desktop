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

namespace snap::collectors::intersection {
namespace {
constexpr double kIntersectionTolerancePixels = 10.0;
constexpr double kPointEpsilon = 1e-8;

struct ActiveGeometry {
    core::sketch::GeometryRef ref;
    core::sketch::SketchEntity entity;
};

bool isIntersectable(const core::sketch::SketchGeometry& geometry) {
    return std::visit([](const auto& value) {
        using T = std::decay_t<decltype(value)>;
        return std::is_same_v<T, core::sketch::Line2> ||
               std::is_same_v<T, core::sketch::Circle2> ||
               std::is_same_v<T, core::sketch::Arc2>;
    }, geometry);
}

std::vector<ActiveGeometry> collectActiveGeometries(
    const SnapRequest& request, const core::sketch::Sketch& sketch) {
    std::vector<ActiveGeometry> result;
    for (const auto& ref : request.activeObjects) {
        if (ref.sub != core::sketch::SubElement::Whole ||
            util::isForbidden(ref, request.forbiddenObjects)) {
            continue;
        }

        const bool alreadyAdded = std::any_of(result.begin(), result.end(), [&](const auto& item) {
            return item.ref.entity == ref.entity;
        });
        if (alreadyAdded) {
            continue;
        }

        auto entity = util::findEntity(sketch, ref.entity);
        if (!entity || !isIntersectable(entity->geometry)) {
            continue;
        }
        result.push_back(ActiveGeometry{ref, *entity});
    }
    return result;
}

void appendIntersectionCandidates(
    std::vector<SnapCandidate>& candidates,
    const SnapRequest& request,
    const render::Camera2D& camera,
    const ActiveGeometry& first,
    const ActiveGeometry& second) {
    geometry::IntersectionOptions options;
    options.lineAsSegment = false;
    const auto intersections = geometry::intersections::intersectGeometries(
        first.entity, second.entity, options);

    for (const auto& intersection : intersections) {
        const geometry::Vec2 point = intersection.position;
        if (!geometry::math::isFinite(point)) {
            continue;
        }
        const double distance = util::distancePixels(camera, request.cursor, point);
        if (distance > kIntersectionTolerancePixels) {
            continue;
        }

        const bool duplicate = std::any_of(candidates.begin(), candidates.end(), [&](const auto& candidate) {
            if (candidate.result.firstSnap.kind != SnapKind::Intersection) {
                return false;
            }
            return geometry::math::distance(util::toVec(candidate.result.point), point) <= kPointEpsilon &&
                ((candidate.result.firstSnap.firstObject == first.ref &&
                  candidate.result.firstSnap.secondObject == second.ref) ||
                 (candidate.result.firstSnap.firstObject == second.ref &&
                  candidate.result.firstSnap.secondObject == first.ref));
        });
        if (duplicate) {
            continue;
        }

        SnapCandidate candidate;
        candidate.result.empty = false;
        candidate.result.point = util::toPoint(point);
        util::setSnapObjects(candidate.result.firstSnap, SnapKind::Intersection,
                             first.ref, second.ref);
        candidate.distancePixels = distance;
        candidate.priority = 90;
        candidates.push_back(std::move(candidate));
    }
}
}

std::vector<SnapCandidate> collect(
    const SnapRequest& request,
    const core::sketch::Sketch& sketch,
    const render::Camera2D& camera) {
    std::vector<SnapCandidate> candidates;
    const auto active = collectActiveGeometries(request, sketch);

    for (std::size_t i = 0; i < active.size(); ++i) {
        for (std::size_t j = i + 1; j < active.size(); ++j) {
            appendIntersectionCandidates(candidates, request, camera, active[i], active[j]);
        }
    }

    return candidates;
}
}
