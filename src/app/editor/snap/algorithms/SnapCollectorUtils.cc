#include "SnapCollectorUtils.h"

#include <algorithm>
#include <cmath>
#include <type_traits>

#include "Camera2D.h"
#include "geometry/ArcAlgorithms.h"
#include "geometry/CircleAlgorithms.h"
#include "geometry/LineAlgorithms.h"

namespace snap::util {
namespace {
constexpr double kEpsilon = 1e-12;

glm::dvec2 toGlm(Vec2 p) noexcept { return {p.x, p.y}; }
}

Vec2 add(Vec2 a, Vec2 b) noexcept { return {a.x + b.x, a.y + b.y}; }
Vec2 subtract(Vec2 a, Vec2 b) noexcept { return {a.x - b.x, a.y - b.y}; }
Vec2 multiply(Vec2 v, double s) noexcept { return {v.x * s, v.y * s}; }
double dot(Vec2 a, Vec2 b) noexcept { return a.x * b.x + a.y * b.y; }
double cross(Vec2 a, Vec2 b) noexcept { return a.x * b.y - a.y * b.x; }
double lengthSquared(Vec2 v) noexcept { return dot(v, v); }
double length(Vec2 v) noexcept { return std::sqrt(lengthSquared(v)); }
double distance(Vec2 a, Vec2 b) noexcept { return length(subtract(a, b)); }
bool finite(Vec2 p) noexcept { return std::isfinite(p.x) && std::isfinite(p.y); }

double distancePixels(const render::Camera2D& camera, Vec2 a, Vec2 b) noexcept {
    const auto sa = camera.worldToScreenLogical(toGlm(a));
    const auto sb = camera.worldToScreenLogical(toGlm(b));
    return glm::length(sa - sb);
}
bool withinPixels(const render::Camera2D& camera, Vec2 a, Vec2 b, double tolerancePx) noexcept {
    return tolerancePx >= 0.0 && distancePixels(camera, a, b) <= tolerancePx;
}

Vec2 toVec(Point2 p) noexcept { return p.position; }
Point2 toPoint(Vec2 p) noexcept { return Point2{p}; }
Line2 toLine(Vec2 a, Vec2 b) noexcept { return Line2{a, b}; }

bool isForbidden(GeometryRef ref, const std::vector<GeometryRef>& forbidden) noexcept {
    for (const auto& blocked : forbidden) {
        if (blocked.entity == ref.entity &&
            (blocked.sub == core::sketch::SubElement::Whole || blocked.sub == ref.sub))
            return true;
    }
    return false;
}
bool isForbiddenEntity(core::sketch::EntityId id, const std::vector<GeometryRef>& forbidden) noexcept {
    return isForbidden(GeometryRef{id, core::sketch::SubElement::Whole}, forbidden);
}

void setSnapObjects(SnapResult::Snap& snap, SnapKind kind, GeometryRef first,
                    GeometryRef second) noexcept {
    snap.kind = kind;
    snap.firstObject = first;
    snap.secondObject = second;
}

std::vector<GeometryRef> snapObjects(const SnapResult::Snap& snap) {
    std::vector<GeometryRef> result;
    if (snap.kind == SnapKind::None) return result;
    result.push_back(snap.firstObject);
    // EntityId zero is invalid, so it is a safe empty sentinel for secondObject.
    if (snap.secondObject.entity.get() != 0) result.push_back(snap.secondObject);
    return result;
}

std::optional<SketchEntity> findEntity(const core::sketch::Sketch& sketch, core::sketch::EntityId id) {
    auto found = sketch.entity(id);
    if (!found) return std::nullopt;
    return found.value();
}

std::optional<core::sketch::SketchGeometry> geometryOf(const core::sketch::Sketch& sketch, GeometryRef ref) {
    if (ref.sub != core::sketch::SubElement::Whole) {
        auto p = sketch.pointPosition(ref);
        if (!p) return std::nullopt;
        return core::sketch::SketchGeometry{Point2{p.value()}};
    }
    auto entity = findEntity(sketch, ref.entity);
    if (!entity) return std::nullopt;
    return entity->geometry;
}

std::vector<core::sketch::PointElement> pointElements(
    const core::sketch::Sketch& sketch,
    const std::vector<GeometryRef>& forbidden) {
    std::vector<core::sketch::PointElement> result;
    auto elements = sketch.pointElements(core::sketch::PointElementScope::All);
    if (!elements) return result;
    result.reserve(elements.value().size());
    for (const auto& element : elements.value()) {
        if (!isForbidden(element.ref, forbidden)) result.push_back(element);
    }
    return result;
}

std::optional<Vec2> closestPointOnGeometry(Vec2 cursor, const core::sketch::SketchGeometry& value) {
    if (!finite(cursor)) return std::nullopt;
    return std::visit([cursor](const auto& g) -> std::optional<Vec2> {
        using T = std::decay_t<decltype(g)>;
        if constexpr (std::is_same_v<T, Point2>) {
            return g.position;
        } else if constexpr (std::is_same_v<T, Line2>) {
            auto p = geometry::detail::closestPointOnSegment(cursor, g);
            return p;
        } else if constexpr (std::is_same_v<T, core::sketch::Circle2>) {
            return geometry::detail::closestPointOnCircle(cursor, g);
        } else if constexpr (std::is_same_v<T, core::sketch::Arc2>) {
            return geometry::detail::closestPointOnArc(cursor, g);
        }
        return std::nullopt;
    }, value);
}

std::optional<Vec2> closestPointOnEntity(Vec2 cursor, const core::sketch::Sketch& sketch, GeometryRef ref) {
    auto geometry = geometryOf(sketch, ref);
    if (!geometry) return std::nullopt;
    return closestPointOnGeometry(cursor, *geometry);
}

std::optional<Vec2> midpointOf(const SketchEntity& entity) noexcept {
    if (const auto* line = std::get_if<Line2>(&entity.geometry))
        return Vec2{(line->start.x + line->end.x) * 0.5, (line->start.y + line->end.y) * 0.5};
    return std::nullopt;
}

std::optional<Projection> projectCursorToDirection(
    Vec2 cursor, Vec2 origin, Vec2 direction, bool ray,
    const render::Camera2D& camera) noexcept {
    if (!finite(cursor) || !finite(origin) || !finite(direction)) return std::nullopt;
    const double len2 = lengthSquared(direction);
    if (len2 <= kEpsilon) return std::nullopt;
    double t = dot(subtract(cursor, origin), direction) / len2;
    if (ray) t = std::max(0.0, t);
    const Vec2 projected = add(origin, multiply(direction, t));
    return Projection{projected, t, distancePixels(camera, cursor, projected)};
}

std::vector<GeometryRef> uniqueRefs(const std::vector<GeometryRef>& refs) {
    std::vector<GeometryRef> result;
    result.reserve(refs.size());
    for (const auto& ref : refs) {
        if (std::find(result.begin(), result.end(), ref) == result.end()) result.push_back(ref);
    }
    return result;
}

} // namespace snap::util
