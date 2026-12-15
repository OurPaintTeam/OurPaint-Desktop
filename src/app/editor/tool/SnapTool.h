#ifndef OURPAINT_SNAPTOOL_H
#define OURPAINT_SNAPTOOL_H

#include <chrono>
#include <functional>
#include <optional>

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

class Picker;
class OverlayModel;

// Keeps the drawing tools' snap requests and feedback independent of the
// candidate provider. Without a provider all tools use the raw sketch point.
class SnapTool
{
public:
    using Query = std::function<std::optional<snap::SnapResult>(const snap::SnapRequest&)>;

private:
    core::Document& document_;
    OverlayModel& overlay_;
    Picker& picker_;

    const app::ConstraintLayout& constraintLayout_;

    Query query_;
    snap::SnapRequest lastRequest_;


    std::chrono::steady_clock::time_point hoverStart_{};
    core::sketch::GeometryRef hoveredRef_;
    bool hoverCaptured_ = false;

    input::MouseMoveEvent lastMouseEvent_{};
    bool hasLastMouseEvent_ = false;

    bool isSnap = false;

public:
    snap::SnapResult snap_results_;
    std::vector<core::sketch::GeometryRef> activeObjects_;

    SnapTool(core::Document& document, OverlayModel& overlay, Picker& picker,
             const app::ConstraintLayout& constraintLayout, Query query = {});

    void snapVisual(const snap::SnapRequest& request);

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
