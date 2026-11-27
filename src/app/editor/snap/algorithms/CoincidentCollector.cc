#include "CoincidentCollector.h"
#include <algorithm>
#include "geometry/ArcAlgorithms.h"
#include "geometry/CircleAlgorithms.h"

namespace snap {
std::vector<SnapCandidate> CoincidentCollector::collect(const SnapRequest& request,
    const core::sketch::Sketch& sketch, const render::Camera2D& camera) const {
    std::vector<SnapCandidate> out;
    const auto forbidden = request.forbiddenObjects;
    auto addCandidate = [&](core::sketch::Vec2 p, core::sketch::GeometryRef ref,
                            double tolerance, int priority) {
        const double d = util::distancePixels(camera, request.cursor, p);
        if (d > tolerance) return;
        SnapCandidate c;
        c.result.empty = false;
        c.result.point = core::sketch::Point2{p};
        util::setSnapObjects(c.result.firstSnap, SnapKind::Coincident, ref);
        c.distancePixels = d;
        c.priority = priority;
        out.push_back(std::move(c));
    };

    // Explicit model point-elements: standalone points, line endpoints, circle
    // centers and arc endpoints/centers. Their wider tolerance beats curve body.
    for (const auto& element : util::pointElements(sketch, forbidden))
        addCandidate(element.position, element.ref, kSpecialPointTolerancePx, 100);

    auto entities = sketch.entities();
    if (!entities) return out;
    for (const auto& entity : entities.value()) {
        const core::sketch::GeometryRef ref{entity.id, core::sketch::SubElement::Whole};
        if (util::isForbidden(ref, forbidden)) continue;

        // A circle has four cardinal snap points in addition to its center.
        if (const auto* circle = std::get_if<core::sketch::Circle2>(&entity.geometry)) {
            const double r = circle->radius;
            const core::sketch::Vec2 cardinals[] = {
                {circle->center.x + r, circle->center.y},
                {circle->center.x, circle->center.y + r},
                {circle->center.x - r, circle->center.y},
                {circle->center.x, circle->center.y - r}
            };
            for (const auto& p : cardinals)
                addCandidate(p, ref, kSpecialPointTolerancePx, 95);
        }

        // Body snap is deliberately lower priority and uses screen-space distance.
        auto closest = util::closestPointOnGeometry(request.cursor, entity.geometry);
        if (closest) addCandidate(*closest, ref, kBodyTolerancePx, 10);
    }

    std::stable_sort(out.begin(), out.end(), [](const SnapCandidate& a, const SnapCandidate& b) {
        if (a.priority != b.priority) return a.priority > b.priority;
        return a.distancePixels < b.distancePixels;
    });
    return out;
}
}
