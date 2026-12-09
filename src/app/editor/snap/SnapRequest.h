#ifndef OURPAINT_SNAP_REQUEST_H_
#define OURPAINT_SNAP_REQUEST_H_

#include <vector>
#include "SnapTypes.h"
#include "sketch/SketchTypes.h"

namespace snap
{
    enum class AnchorRole
    {
        None,
        Center,
        Body,
        Start,
        End
    };

    struct AnchorsObject
    {
        core::sketch::Point2 position;
        AnchorRole anchor = AnchorRole::None;
    };

    struct SnapRequest
    {
        core::sketch::Vec2 cursor;
        ActionType action = ActionType::None;
        PrimitiveType primitive = PrimitiveType::None;
        DrawState drawState = DrawState::None;
        std::vector<AnchorsObject> anchors;
        std::vector<core::sketch::GeometryRef> forbiddenObjects;
        std::vector<core::sketch::GeometryRef> activeObjects;
    };
} // namespace snap
#endif
