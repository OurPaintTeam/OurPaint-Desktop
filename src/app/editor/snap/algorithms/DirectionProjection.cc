#include "DirectionProjection.h"

#include <algorithm>

#include "CameraMetrics.h"
#include "geometry/primitives/VectorMath.h"

namespace snap::util
{
    namespace
    {
        constexpr double kEpsilon = 1e-12;
    }

    std::optional<Projection> projectCursorToDirection(
        Vec2 cursor, Vec2 origin, Vec2 direction, bool ray, const render::Camera2D& camera) noexcept
    {
        if (!geometry::math::isFinite(cursor) || !geometry::math::isFinite(origin) ||
            !geometry::math::isFinite(direction))
        {
            return std::nullopt;
        }

        const double directionLengthSquared = geometry::math::lengthSquared(direction);
        if (directionLengthSquared <= kEpsilon)
        {
            return std::nullopt;
        }

        double parameter = geometry::math::dot(geometry::math::subtract(cursor, origin), direction) /
            directionLengthSquared;
        if (ray)
        {
            parameter = std::max(0.0, parameter);
        }

        const Vec2 projected = geometry::math::add(origin, geometry::math::multiply(direction, parameter));
        return Projection{projected, parameter, distancePixels(camera, cursor, projected)};
    }
} // namespace snap::util
