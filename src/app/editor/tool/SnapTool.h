#ifndef OURPAINT_SNAPTOOL_H
#define OURPAINT_SNAPTOOL_H

#include <chrono>

#include "InputEvents.h"
#include "SnapRequest.h"
#include "SnapResult.h"

namespace app
{
    class ConstraintLayout;
}

namespace core
{
    class Document;
}

namespace snap {
    class SnapSystem;
}

class Picker;
class OverlayModel;

class SnapTool
{
private:
    core::Document& document_;
    OverlayModel& overlay_;
    Picker& picker_;
    std::vector<snap::SnapResult> results_;
    snap::SnapResult currentResult_;
    std::vector<core::sketch::GeometryRef> activeObjects_;

    const app::ConstraintLayout& constraintLayout_;

    const snap::SnapSystem& snap_;
    snap::SnapRequest lastRequest_;


    std::chrono::steady_clock::time_point hoverStart_{};
    core::sketch::GeometryRef hoveredRef_;
    bool hoverCaptured_ = false;

    input::MouseMoveEvent lastMouseEvent_{};
    bool hasLastMouseEvent_ = false;

    bool isSnap = true;

public:


    SnapTool(core::Document& document, OverlayModel& overlay, Picker& picker,
             const app::ConstraintLayout& constraintLayout, const snap::SnapSystem& snap);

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
