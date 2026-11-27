#include "MidpointCollector.h"
#include <algorithm>
namespace snap {
std::vector<SnapCandidate> MidpointCollector::collect(const SnapRequest& request,
    const core::sketch::Sketch& sketch, const render::Camera2D& camera) const {
    std::vector<SnapCandidate> out;
    auto entities = sketch.lines();
    if (!entities) return out;
    for (const auto& entity : entities.value()) {
        const core::sketch::GeometryRef ref{entity.id, core::sketch::SubElement::Whole};
        if (util::isForbidden(ref, request.forbiddenObjects)) continue;
        auto midpoint = util::midpointOf(entity);
        if (!midpoint) continue;
        const double d = util::distancePixels(camera, request.cursor, *midpoint);
        if (d > kTolerancePixels) continue;
        SnapCandidate c;
        c.result.empty = false;
        c.result.point = core::sketch::Point2{*midpoint};
        util::setSnapObjects(c.result.firstSnap, SnapKind::Midpoint, ref);
        c.distancePixels = d;
        c.priority = 90;
        out.push_back(std::move(c));
    }
    std::stable_sort(out.begin(), out.end(), [](const auto& a, const auto& b) {
        if (a.priority != b.priority) return a.priority > b.priority;
        return a.distancePixels < b.distancePixels;
    });
    return out;
}
}
