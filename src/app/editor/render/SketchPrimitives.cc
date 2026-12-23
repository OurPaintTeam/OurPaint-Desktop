#include "SketchPrimitives.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "SketchProjection.h"
#include "Tessellation.h"

namespace app {
namespace {

using namespace core::sketch;

// Sketch has no geometry revision. Compare detached values so edits, solves and
// undo in another view are visible even when the number of entities is unchanged.
bool unchanged(const SketchEntity& a, const SketchEntity& b) {
    if (a.id != b.id || a.construction != b.construction || a.geometry.index() != b.geometry.index()) {
        return false;
    }
    if (const auto* point = std::get_if<Point2>(&a.geometry)) {
        return point->position == std::get<Point2>(b.geometry).position;
    }
    if (const auto* line = std::get_if<Line2>(&a.geometry)) {
        const auto& other = std::get<Line2>(b.geometry);
        return line->start == other.start && line->end == other.end;
    }
    if (const auto* circle = std::get_if<Circle2>(&a.geometry)) {
        const auto& other = std::get<Circle2>(b.geometry);
        return circle->center == other.center && circle->radius == other.radius;
    }
    if (const auto* arc = std::get_if<Arc2>(&a.geometry)) {
        const auto& other = std::get<Arc2>(b.geometry);
        return arc->center == other.center && arc->start == other.start && arc->end == other.end;
    }
    const auto& first = std::get<NurbsCurve2>(a.geometry);
    const auto& second = std::get<NurbsCurve2>(b.geometry);
    return first.degree == second.degree && first.weights == second.weights && first.knots == second.knots &&
           std::ranges::equal(first.controlPoints, second.controlPoints, {}, &Point2::position, &Point2::position);
}

bool representable(Vec2 v) {
    constexpr double limit = std::numeric_limits<float>::max();
    return std::abs(v.x) <= limit && std::abs(v.y) <= limit;
}

glm::vec3 onPlane(Vec2 v) { return SketchProjection::sketchToWorld({v.x, v.y}); }

}  // namespace

void SketchPrimitives::update() {
    auto entities = sketch_.entities();
    const double deviation = tolerance();
    if (entities && deviation == tolerance_ && std::ranges::equal(entities_, entities.value(), unchanged)) {
        return;
    }

    ++revision_;
    points_.clear();
    curves_.clear();
    segments_.clear();
    entities_.clear();
    tolerance_ = 0;
    const auto points = sketch_.pointElements();
    if (!entities || !points) {
        return;
    }

    entities_ = std::move(entities.value());
    tolerance_ = deviation;
    points_.reserve(points.value().size());
    for (const auto& point : points.value()) {
        if (representable(point.position)) {
            points_.push_back({point.ref, onPlane(point.position)});
        }
    }

    const auto append = [&](const Line2& line) {
        if (representable(line.start) && representable(line.end)) {
            const auto start = onPlane(line.start);
            const auto end = onPlane(line.end);
            if (start != end) {
                segments_.push_back({start, end});
            }
        }
    };
    for (const auto& entity : entities_) {
        const auto& geometry = entity.geometry;
        const auto first = segments_.size();
        if (const auto* line = std::get_if<Line2>(&geometry)) {
            append(*line);
        } else if (const auto* circle = std::get_if<Circle2>(&geometry)) {
            std::ranges::for_each(tessellation::tessellateCircle(*circle, deviation), append);
        } else if (const auto* arc = std::get_if<Arc2>(&geometry)) {
            std::ranges::for_each(tessellation::tessellateArc(*arc, deviation), append);
        } else if (const auto* nurbs = std::get_if<NurbsCurve2>(&geometry)) {
            std::ranges::for_each(tessellation::tessellateNurbs(*nurbs, deviation), append);
        }
        if (first < segments_.size()) {
            curves_.push_back({{entity.id}, entityKind(geometry), entity.construction, first, segments_.size() - first});
        }
    }
}

}  // namespace app
