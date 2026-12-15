#ifndef OURPAINT_SNAP_REQUEST_H_
#define OURPAINT_SNAP_REQUEST_H_

#include <optional>
#include <variant>
#include <vector>

#include "SnapTypes.h"
#include "sketch/SketchTypes.h"

namespace snap {

struct SnapRequest {
    core::sketch::Vec2                     cursor;
    ActionType                             action    = ActionType::None;
    PrimitiveType                          primitive = PrimitiveType::None;
    DrawState                              drawState = DrawState::None;
    std::optional<core::sketch::SketchGeometry> geometryObject = std::nullopt;
    std::vector<core::sketch::GeometryRef> forbiddenObjects;
    std::vector<core::sketch::GeometryRef> activeObjects;
};

// For Line/End, the first point of the visual construction geometry is the
// fixed start point. Snap must not use the mutable cursor/end point as anchor.
inline std::optional<core::sketch::Vec2> constructionStartPoint(const SnapRequest& request) {
    if (request.primitive != PrimitiveType::Line || request.drawState != DrawState::End || !request.geometryObject) {
        return std::nullopt;
    }
    if (const auto* line = std::get_if<core::sketch::Line2>(&*request.geometryObject)) {
        return line->start;
    }
    return std::nullopt;
}
}  // namespace snap
#endif
