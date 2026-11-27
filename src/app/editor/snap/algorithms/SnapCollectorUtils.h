#ifndef OURPAINT_SNAP_COLLECTOR_UTILS_H_
#define OURPAINT_SNAP_COLLECTOR_UTILS_H_

#include <optional>
#include <vector>

#include "../SnapSystem.h"
#include "sketch/Sketch.h"

namespace snap::util {
using Vec2 = core::sketch::Vec2;
using Point2 = core::sketch::Point2;
using Line2 = core::sketch::Line2;
using GeometryRef = core::sketch::GeometryRef;
using SketchEntity = core::sketch::SketchEntity;

// World-space vector helpers. These keep snap code independent of glm geometry.
Vec2 add(Vec2 a, Vec2 b) noexcept;
Vec2 subtract(Vec2 a, Vec2 b) noexcept;
Vec2 multiply(Vec2 v, double scalar) noexcept;
double dot(Vec2 a, Vec2 b) noexcept;
double cross(Vec2 a, Vec2 b) noexcept;
double lengthSquared(Vec2 v) noexcept;
double length(Vec2 v) noexcept;
double distance(Vec2 a, Vec2 b) noexcept;
bool finite(Vec2 p) noexcept;

// All interactive tolerances are measured in logical screen pixels, so zoom and
// device-pixel-ratio do not change the perceived snap radius.
double distancePixels(const render::Camera2D& camera, Vec2 a, Vec2 b) noexcept;
bool withinPixels(const render::Camera2D& camera, Vec2 a, Vec2 b, double tolerancePx) noexcept;

Vec2 toVec(Point2 p) noexcept;
Point2 toPoint(Vec2 p) noexcept;
Line2 toLine(Vec2 a, Vec2 b) noexcept;

// A forbidden whole-entity ref excludes every sub-element of that entity.
// A forbidden sub-element ref excludes only that exact sub-element.
bool isForbidden(GeometryRef ref, const std::vector<GeometryRef>& forbidden) noexcept;
// True only when the whole entity is forbidden. A forbidden sub-element does
// not suppress unrelated parts of the same entity.
bool isForbiddenEntity(core::sketch::EntityId id, const std::vector<GeometryRef>& forbidden) noexcept;

// SnapResult::Snap stores at most two target refs. Empty second ref means that
// the condition is associated with only one object.
void setSnapObjects(SnapResult::Snap& snap, SnapKind kind, GeometryRef first,
                    GeometryRef second = GeometryRef{core::sketch::EntityId{0}, core::sketch::SubElement::Whole}) noexcept;
std::vector<GeometryRef> snapObjects(const SnapResult::Snap& snap);
std::optional<SketchEntity> findEntity(const core::sketch::Sketch& sketch, core::sketch::EntityId id);
std::optional<core::sketch::SketchGeometry> geometryOf(const core::sketch::Sketch& sketch, GeometryRef ref);

// Returns all model point-elements (standalone points, curve endpoints and
// centers), excluding forbidden refs. The Sketch API owns the authoritative
// mapping from GeometryRef to world position.
std::vector<core::sketch::PointElement> pointElements(
    const core::sketch::Sketch& sketch,
    const std::vector<GeometryRef>& forbidden);

// Closest point on the finite entity geometry. For arcs the angular sweep is
// respected; for circles the result is on the circumference.
std::optional<Vec2> closestPointOnGeometry(Vec2 cursor, const core::sketch::SketchGeometry& geometry);
std::optional<Vec2> closestPointOnEntity(Vec2 cursor, const core::sketch::Sketch& sketch, GeometryRef ref);

// Midpoint of a line segment. Other geometry types intentionally return nullopt.
std::optional<Vec2> midpointOf(const core::sketch::SketchEntity& entity) noexcept;

// Utility for building the finite guide segment from an origin to the projection
// of cursor onto a ray/line. For a ray, t is clamped to >= 0; for a line it is free.
struct Projection {
    Vec2 point;
    double parameter = 0.0;
    double distancePixels = 0.0;
};
std::optional<Projection> projectCursorToDirection(
    Vec2 cursor,
    Vec2 origin,
    Vec2 direction,
    bool ray,
    const render::Camera2D& camera) noexcept;

// Deduplicates refs while preserving their original order.
std::vector<GeometryRef> uniqueRefs(const std::vector<GeometryRef>& refs);

} // namespace snap::util
#endif // OURPAINT_SNAP_COLLECTOR_UTILS_H_
