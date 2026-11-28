#include "CameraMetrics.h"
#include "GeometryQueries.h"
#include "SketchGeometryProvider.h"
#include "SnapObjectUtils.h"
#include "geometry/primitives/VectorMath.h"

#include <algorithm>
#include <variant>

namespace snap::collectors::coincident {
namespace {
constexpr double kSpecialPointTolerancePixels = 18.0;
constexpr double kBodyTolerancePixels = 18.0;
}

std::vector<SnapCandidate> collect(const SnapRequest& request,
    const core::sketch::Sketch& sketch, const render::Camera2D& camera) {
    std::vector<SnapCandidate> candidates;
    const auto& forbidden = request.forbiddenObjects;

    const bool curveBodyMode =
        (request.primitive == PrimitiveType::Circle || request.primitive == PrimitiveType::Arc) &&
        request.drawState == DrawState::Body;

    auto addCandidate = [&](core::sketch::Vec2 point, core::sketch::GeometryRef ref,
                            SnapKind kind, double tolerance, int priority) {
        const double distance = util::distancePixels(camera, request.cursor, point);
        if (distance > tolerance) {
            return;
        }

        SnapCandidate candidate;
        candidate.result.empty = false;
        candidate.result.point = core::sketch::Point2{point};
        util::setSnapObjects(candidate.result.firstSnap, kind, ref);
        candidate.distancePixels = distance;
        candidate.priority = priority;
        candidates.push_back(std::move(candidate));
    };

    // Explicit model point-elements: standalone points, curve endpoints and centers.
    for (const auto& element : util::pointElements(sketch, forbidden)) {
        addCandidate(element.position, element.ref, SnapKind::Coincident,
                     kSpecialPointTolerancePixels, 100);
    }

    auto entities = sketch.entities();
    if (!entities) {
        return candidates;
    }

    for (const auto& entity : entities.value()) {
        const core::sketch::GeometryRef ref{entity.id, core::sketch::SubElement::Whole};
        if (util::isForbidden(ref, forbidden)) {
            continue;
        }

        if (const auto* circle = std::get_if<core::sketch::Circle2>(&entity.geometry)) {
            const double radius = circle->radius;
            const core::sketch::Vec2 cardinals[] = {
                {circle->center.x + radius, circle->center.y},
                {circle->center.x, circle->center.y + radius},
                {circle->center.x - radius, circle->center.y},
                {circle->center.x, circle->center.y - radius}
            };
            for (const auto& point : cardinals) {
                addCandidate(point, ref, curveBodyMode ? SnapKind::Tangent : SnapKind::Coincident,
                             kSpecialPointTolerancePixels, 95);
            }
        }

        if (curveBodyMode && std::holds_alternative<core::sketch::Point2>(entity.geometry)) {
            continue;
        }

        auto closest = util::closestPointOnGeometry(request.cursor, entity.geometry);
        if (closest) {
            addCandidate(*closest, ref,
                         curveBodyMode ? SnapKind::Tangent : SnapKind::Coincident,
                         kBodyTolerancePixels, 65);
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
}
