#ifndef OURPAINT_DIRECTIONCOLLECT_H
#define OURPAINT_DIRECTIONCOLLECT_H


#include <cmath>
#include <optional>

#include "AxisRelations.h"
#include "SketchTypes.h"
#include "SnapTypes.h"



namespace snap::detail {
    struct AxisSnap {
        snap::SnapKind kind = snap::SnapKind::None;
        core::sketch::Point2 point;
        core::sketch::Line2 guide;
    };

    inline std::optional<AxisSnap> collectAxisSnap(
        const core::sketch::Vec2& cursor,
        const core::sketch::Vec2& anchor,
        double toleranceDegrees)
    {
        using namespace geometry::relations;
        using core::sketch::Vec2;
        using core::sketch::Point2;
        using core::sketch::Line2;

        const Vec2 direction{cursor.x - anchor.x, cursor.y - anchor.y};
        if (std::hypot(direction.x, direction.y) <= kDirectionEpsilon) {
            return std::nullopt;
        }

        AxisSnap result;
        if (isNearHorizontal(direction, toleranceDegrees)) {
            result.kind  = SnapKind::Horizontal;
            result.point = Point2{cursor.x, anchor.y};
        } else if (isNearVertical(direction, toleranceDegrees)) {
            result.kind  = SnapKind::Vertical;
            result.point = Point2{anchor.x, cursor.y};
        } else {
            return std::nullopt;
        }

        result.guide = Line2{anchor, result.point.position};
        return result;
    }

} // namespace snap::detail

#endif //OURPAINT_DIRECTIONCOLLECT_H
