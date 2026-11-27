#ifndef OURPAINT_APP_SNAP_SYSTEM_H_
#define OURPAINT_APP_SNAP_SYSTEM_H_

#include <optional>
#include <vector>
#include "SnapTypes.h"
#include "sketch/SketchTypes.h"

namespace render { class Camera2D; }
namespace core::sketch { class Sketch; }

namespace snap {
struct SnapRequest {
    core::sketch::Vec2 cursor;
    ActionType action = ActionType::None;
    PrimitiveType primitive = PrimitiveType::None;
    DrawState drawState = DrawState::None;
    std::vector<core::sketch::Point2> anchors;
    std::vector<core::sketch::GeometryRef> forbiddenObjects;
    std::vector<core::sketch::GeometryRef> activeObjects;
};
struct SnapResult {
    bool empty = true;
    core::sketch::Point2 point;
    struct Snap {
        SnapKind kind = SnapKind::None;
        // A single snap condition may depend on one object (Coincident) or
        // on a pair (Intersection, Parallel, Perpendicular, Tangent, etc.).
        core::sketch::GeometryRef firstObject{core::sketch::EntityId{0}, core::sketch::SubElement::Whole};
        core::sketch::GeometryRef secondObject{core::sketch::EntityId{0}, core::sketch::SubElement::Whole};
    };
    std::vector<core::sketch::Line2> guides;
    Snap firstSnap;
    Snap secondSnap;
};
struct SnapCandidate {
    SnapResult result;
    double distancePixels = 0.0;
    int priority = 0;
};
class SnapSystem {
public:
    explicit SnapSystem(const core::sketch::Sketch& sketch, const render::Camera2D& camera);
    std::optional<SnapResult> getSnapCandidates(const SnapRequest& request) const;
private:
    std::optional<SnapCandidate> parserRequest(const SnapRequest& request) const;
    std::optional<SnapCandidate> snapForDrawing(const SnapRequest& request) const;
    const core::sketch::Sketch& sketch_;
    const render::Camera2D& camera_;
};
} // namespace snap
#endif
