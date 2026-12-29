#include "GeometryQueries.h"

#include <limits>
#include <type_traits>
#include <variant>

#include "NurbsGeometry.h"
#include "SketchGeometryProvider.h"
#include "geometry/primitives/VectorMath.h"
#include "geometry/primitives/ArcAlgorithms.h"
#include "geometry/primitives/CircleAlgorithms.h"
#include "geometry/primitives/SegmentAlgorithms.h"

namespace snap::util {
std::optional<Vec2> closestPointOnGeometry(Vec2 cursor, const core::sketch::SketchGeometry& geometry) {
    if (!geometry::math::isFinite(cursor)) {
        return std::nullopt;
    }

    return std::visit([cursor](const auto& value) -> std::optional<Vec2> {
        using T = std::decay_t<decltype(value)>;
        if constexpr (std::is_same_v<T, Point2>) {
            return value.position;
        } else if constexpr (std::is_same_v<T, Line2>) {
            return geometry::primitives::closestPointOnSegment(cursor, value);
        } else if constexpr (std::is_same_v<T, core::sketch::Circle2>) {
            return geometry::primitives::closestPointOnCircle(cursor, value);
        } else if constexpr (std::is_same_v<T, core::sketch::Arc2>) {
            return geometry::primitives::closestPointOnArc(cursor, value);
        } else if constexpr (std::is_same_v<T, core::sketch::NurbsCurve2>) {
            return nurbs::closestPoint(cursor, value);
        }
        return std::nullopt;
    }, geometry);
}


std::optional<Vec2> closestPointOnEntity(Vec2 cursor, const core::sketch::Sketch& sketch, GeometryRef ref) {
    auto geometry = geometryOf(sketch, ref);
    if (!geometry) {
        return std::nullopt;
    }
    return closestPointOnGeometry(cursor, *geometry);
}


std::optional<Vec2> midpointOf(const SketchEntity& entity) noexcept {
    if (const auto* line = std::get_if<Line2>(&entity.geometry)) {
        return geometry::math::midpoint(*line);
    }
    if (const auto* arc = std::get_if<core::sketch::Arc2>(&entity.geometry)) {
        return geometry::primitives::arcMidpoint(*arc);
    }
    return std::nullopt;
}
} // namespace snap::util