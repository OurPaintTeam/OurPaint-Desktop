#ifndef OURPAINT_APP_SNAP_SYSTEM_H_
#define OURPAINT_APP_SNAP_SYSTEM_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "SnapTypes.h"
#include "geometry/GeometryTypes.h"
#include "sketch/SketchTypes.h"

namespace render
{
    class Camera2D;
}

namespace core::sketch
{
    class Sketch;
}

namespace snap
{
    struct SnapRequest
    {
        core::sketch::Vec2 cursor;
        ActionType action = ActionType::None;
        PrimitiveType primitive = PrimitiveType::None;
        DrawState drawState = DrawState::None;
        std::vector<core::sketch::Point2> anchors;
        std::vector<core::sketch::GeometryRef> forbiddenObjects;
        std::vector<core::sketch::GeometryRef> activeObjects;
    };

    struct SnapResult
    {
        core::sketch::Point2 point;

        struct Snap {
            SnapKind kind = SnapKind::None;
            std::vector<core::sketch::GeometryRef> objects;
            std::vector<core::sketch::Line2> guides;
        };
        std::vector<Snap> snaps;
    };


    struct SnapCandidate
    {
        SnapResult result;
        double distanceSquared = 0.0;
        int priority = 0;
    };

    class SnapSystem
    {
    private:
        const core::sketch::Sketch& sketch_;
        const render::Camera2D& camera_;

    public:
        explicit SnapSystem(const core::sketch::Sketch& sketch, const render::Camera2D& camera);
        SnapResult getSnapCandidates(const SnapRequest& request) const;

    private:
        SnapResult parserRequest(const SnapRequest& snapRequest) const;
        SnapResult snapForDrawing(const SnapRequest& request) const;
        std::optional<SnapCandidate> collectDirection(const SnapRequest&) const;

        std::optional<SnapCandidate> collectCoincident(const SnapRequest& request) const;
        std::optional<SnapCandidate> collectMidpoint(const SnapRequest& request) const;
        std::optional<SnapCandidate> collectIntersection(const SnapRequest& request) const;
        std::optional<SnapCandidate> collectExtendedIntersection(const SnapRequest& request) const;
        std::optional<SnapCandidate> collectVirtualIntersection(const SnapRequest& request) const;
    };
} // namespace snap

#endif  // OURPAINT_APP_SNAP_SYSTEM_H_
