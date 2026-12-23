#include "Cpu3dPicker.h"

#include <algorithm>
#include <cmath>

#include "render/SketchPrimitives.h"

namespace {

using app::SketchPrimitives;
using core::sketch::EntityKind;
using core::sketch::GeometryRef;
using render::ProjectedPoint;

constexpr double kPickRadiusPx = 5.0;

struct ProjectedSegment {
    ProjectedPoint start;
    ProjectedPoint end;
    bool clipped;
};

// Compute the matrix once per linear scan. Retain off-screen XY so a line
// crossing the viewport can be picked even when neither endpoint is visible.
class Projection {
public:
    explicit Projection(const render::Camera3D& camera)
        : matrix_(camera.viewProjectionMatrix()), halfSize_(camera.viewport().logicalWidth * 0.5f, camera.viewport().logicalHeight * 0.5f) {}

    std::optional<ProjectedPoint> point(glm::vec3 position) const {
        const auto clip = matrix_ * glm::vec4(position, 1.0f);
        if (std::abs(clip.z) > clip.w) {
            return std::nullopt;
        }
        return project(clip);
    }

    std::optional<ProjectedSegment> segment(const SketchPrimitives::Segment& segment) const {
        auto a = matrix_ * glm::vec4(segment.start, 1.0f);
        auto b = matrix_ * glm::vec4(segment.end, 1.0f);
        bool clipped = false;
        // Clip the center line to the near and far planes before perspective division.
        for (const float sign : {1.0f, -1.0f}) {
            const float da = a.w + sign * a.z;
            const float db = b.w + sign * b.z;
            if (da < 0 && db < 0) {
                return std::nullopt;
            }
            if (da < 0 || db < 0) {
                const auto intersection = glm::mix(a, b, da / (da - db));
                (da < 0 ? a : b) = intersection;
                clipped = true;
            }
        }
        const auto start = project(a);
        const auto end = project(b);
        if (!start || !end || start->screen == end->screen) {
            return std::nullopt;
        }
        return ProjectedSegment{*start, *end, clipped};
    }

private:
    std::optional<ProjectedPoint> project(glm::vec4 clip) const {
        if (!(clip.w > 0)) {
            return std::nullopt;
        }
        const auto ndc = glm::vec3(clip) / clip.w;
        const auto screen = glm::vec2(1 + ndc.x, 1 - ndc.y) * halfSize_;
        if (!std::isfinite(screen.x) || !std::isfinite(screen.y) || !std::isfinite(ndc.z)) {
            return std::nullopt;
        }
        return ProjectedPoint{screen, ndc.z};
    }

    glm::mat4 matrix_;
    glm::vec2 halfSize_;
};

struct Nearest {
    std::optional<GeometryPickResult> hit;
    double distanceSquared = kPickRadiusPx * kPickRadiusPx;
    double depth = 1;

    void consider(GeometryRef ref, glm::dvec2 offset, double z) {
        const double distance = glm::dot(offset, offset);
        if (distance < distanceSquared || (distance == distanceSquared && (!hit || z < depth || (z == depth && ref < hit->ref)))) {
            hit = GeometryPickResult{ref};
            distanceSquared = distance;
            depth = z;
        }
    }
};

std::optional<GeometryPickResult> nearestPoint(const SketchPrimitives& primitives, const Projection& projection, glm::dvec2 cursor) {
    Nearest nearest;
    for (const auto& point : primitives.points()) {
        if (const auto p = projection.point(point.position)) {
            nearest.consider(point.ref, glm::dvec2(p->screen) - cursor, p->depth);
        }
    }
    return nearest.hit;
}

std::optional<GeometryPickResult> nearestCurve(const SketchPrimitives& primitives, const Projection& projection, glm::dvec2 cursor,
                                               std::optional<EntityKind> kind = std::nullopt) {
    Nearest nearest;
    for (const auto& curve : primitives.curves()) {
        if (kind && curve.kind != *kind) {
            continue;
        }
        for (const auto& segment : primitives.segments(curve)) {
            const auto line = projection.segment(segment);
            if (!line) {
                continue;
            }
            const glm::dvec2 start = line->start.screen;
            const auto direction = glm::dvec2(line->end.screen) - start;
            const double t = std::clamp(glm::dot(cursor - start, direction) / glm::dot(direction, direction), 0.0, 1.0);
            nearest.consider(curve.ref, start + t * direction - cursor, std::lerp(line->start.depth, line->end.depth, t));
        }
    }
    return nearest.hit;
}

struct Rect {
    glm::dvec2 min;
    glm::dvec2 max;

    bool contains(glm::dvec2 p) const { return p.x >= min.x && p.x <= max.x && p.y >= min.y && p.y <= max.y; }

    bool intersects(glm::dvec2 a, glm::dvec2 b) const {
        double enter = 0;
        double leave = 1;
        for (int axis = 0; axis < 2; ++axis) {
            const double delta = b[axis] - a[axis];
            if (delta == 0) {
                if (a[axis] < min[axis] || a[axis] > max[axis]) {
                    return false;
                }
                continue;
            }
            const double first = (min[axis] - a[axis]) / delta;
            const double last = (max[axis] - a[axis]) / delta;
            enter = std::max(enter, std::min(first, last));
            leave = std::min(leave, std::max(first, last));
        }
        return enter <= leave;
    }
};

}  // namespace

std::optional<GeometryPickResult> Cpu3dPicker::pickGeometryAtScreenLogical(double x, double y) const {
    primitives_.update();
    const Projection projection(primitives_.camera());
    if (const auto point = nearestPoint(primitives_, projection, {x, y})) {
        return point;
    }
    return nearestCurve(primitives_, projection, {x, y});
}

std::optional<GeometryPickResult> Cpu3dPicker::pickPointAtScreenLogical(double x, double y) const {
    primitives_.update();
    return nearestPoint(primitives_, Projection(primitives_.camera()), {x, y});
}

std::optional<GeometryPickResult> Cpu3dPicker::pickCurveAtScreenLogical(double x, double y, std::optional<EntityKind> kind) const {
    primitives_.update();
    return nearestCurve(primitives_, Projection(primitives_.camera()), {x, y}, kind);
}

std::optional<GeometryPickResult> Cpu3dPicker::pickLineAtScreenLogical(double x, double y) const { return pickCurveAtScreenLogical(x, y, EntityKind::Line); }

std::optional<GeometryPickResult> Cpu3dPicker::pickCircleAtScreenLogical(double x, double y) const {
    return pickCurveAtScreenLogical(x, y, EntityKind::Circle);
}

std::optional<GeometryPickResult> Cpu3dPicker::pickArcAtScreenLogical(double x, double y) const { return pickCurveAtScreenLogical(x, y, EntityKind::Arc); }

std::vector<GeometryRef> Cpu3dPicker::pickInRectAtScreenLogical(double x1, double y1, double x2, double y2, app::RectSelectionMode mode) const {
    if (!std::isfinite(x1) || !std::isfinite(x2) || !std::isfinite(y1) || !std::isfinite(y2)) {
        return {};
    }
    primitives_.update();
    const Projection projection(primitives_.camera());
    const Rect rect{{std::min(x1, x2), std::min(y1, y2)}, {std::max(x1, x2), std::max(y1, y2)}};
    std::vector<GeometryRef> selected;
    for (const auto& point : primitives_.points()) {
        if (const auto p = projection.point(point.position); p && rect.contains(p->screen)) {
            selected.push_back(point.ref);
        }
    }
    for (const auto& curve : primitives_.curves()) {
        const auto segments = primitives_.segments(curve);
        const auto matches = [&](const auto& segment) {
            const auto line = projection.segment(segment);
            if (!line) {
                return false;
            }
            if (mode == app::RectSelectionMode::Window) {
                return !line->clipped && rect.contains(line->start.screen) && rect.contains(line->end.screen);
            }
            return rect.intersects(line->start.screen, line->end.screen);
        };
        if (mode == app::RectSelectionMode::Window ? std::ranges::all_of(segments, matches) : std::ranges::any_of(segments, matches)) {
            selected.push_back(curve.ref);
        }
    }
    return selected;
}
