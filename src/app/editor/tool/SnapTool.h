#ifndef OURPAINT_SNAPTOOL_H
#define OURPAINT_SNAPTOOL_H

#include <chrono>

#include "InputEvents.h"
#include "SnapRequest.h"
#include "SnapResult.h"

namespace snap
{
    class SnapSystem;
}

namespace app
{
    class ConstraintLayout;
}

namespace core
{
    class Document;
}

class Cpu2dPicker;
class OverlayModel;

namespace render
{
    class Camera2D;
}

class SnapTool
{
private:
    core::Document& document_;
    render::Camera2D& camera_;
    OverlayModel& overlay_;
    Cpu2dPicker& picker_;
    std::vector<snap::SnapResult> results_;
    snap::SnapResult currentResult_;
    std::vector<core::sketch::GeometryRef> activeObjects_;

    const app::ConstraintLayout& constraintLayout_;

    snap::SnapSystem& snap_;
    snap::SnapRequest lastRequest_;


    std::chrono::steady_clock::time_point hoverStart_{};
    core::sketch::GeometryRef hoveredRef_;
    bool hoverCaptured_ = false;

    input::MouseMoveEvent lastMouseEvent_{};
    bool hasLastMouseEvent_ = false;

    bool isSnap = true;

public:


    SnapTool(core::Document& document, render::Camera2D& camera, snap::SnapSystem& snap,
             OverlayModel& overlay, Cpu2dPicker& picker,
             const app::ConstraintLayout& constraint_layout);

    snap::SnapResult currentResult();
    snap::SnapResult pushSnapResult();
    snap::SnapResult popSnapResult();
    void clearSnaps();

    void snapVisual(snap::SnapRequest& request);

    bool applySnapConstraint(const snap::SnapResult& result,
                             const core::sketch::GeometryRef& newPoint) const;

    bool updateActiveFromPicker(const input::MouseMoveEvent& e);

    void snapVisualClear();
    void clearActiveSnap();

    bool refreshActiveObject();
    void refreshActiveVisual();
    void setSnapFlag(const bool flag);
};


#endif //OURPAINT_SNAPTOOL_H
