#ifndef OURPAINT_APPLICATION_SKETCH_EDITOR_H_
#define OURPAINT_APPLICATION_SKETCH_EDITOR_H_

#include <functional>
#include <optional>

#include "../../core/DocumentManager.h"
#include "SketchProjection.h"
#include "snap/SnapSystem.h"
#include "pick/Cpu3dPicker.h"
#include "render/SketchPrimitives.h"
#include "OverlayModel.h"
#include "tool/ArcTool.h"
#include "tool/CircleTool.h"
#include "tool/ConstraintTool.h"
#include "tool/ConstructionTool.h"
#include "tool/CursorTool.h"
#include "tool/IInteractionTool.h"
#include "tool/LineTool.h"
#include "tool/NurbsTool.h"
#include "tool/PointTool.h"
#include "tool/SnapTool.h"
#include "tool/ToolId.h"

namespace app {

// One editing session per document view. Tools borrow a common projection
// for input and a picker for identifying sketch elements. Keeping the projection,
// pickable primitives and temporary tool state here lets two views edit the
// same document with different camera positions, scales and selections.
class SketchEditor {
public:
    using ToolChangedCallback = std::function<void(ToolId)>;

    SketchEditor(core::Document& document, const render::Camera& view, OverlayModel& overlay,
                 const app::ConstraintLayout& constraintLayout, app::ConstraintPresentationState& constraintPresentation);
    ~SketchEditor();

    void selectTool(ToolId id, std::optional<double> value = std::nullopt);
    bool canToggleConstruction() const { return constructionTool_.canToggle(); }

    IInteractionTool* activeTool();
    SnapTool* snapTool();
    const SketchProjection& projection() const { return projection_; }
    SketchPrimitives& primitives() { return primitives_; }
    ToolId activeToolId() const noexcept;
    // Called synchronously after a tool or mode change; does not replay the current state.
    void setToolChangedCallback(ToolChangedCallback callback);

private:
    core::Document& document_;
    SketchProjection projection_;
    OverlayModel& overlay_;

    SketchPrimitives primitives_;
    Cpu3dPicker picker_;
    snap::SnapSystem snap_;

    IInteractionTool* activeTool_;
    ToolId activeToolId_ = ToolId::Cursor;
    ToolChangedCallback toolChangedCallback_;

    // Tools
    SnapTool snapTool_;
    CursorTool cursorTool_;

    PointTool pointTool_;
    LineTool lineTool_;
    CircleTool circleTool_;
    ArcTool arcTool_;
    NurbsTool bezierTool_;

    ConstraintTool constraintTool_;
    ConstructionTool constructionTool_;
};

}

#endif // ! OURPAINT_APPLICATION_SKETCH_EDITOR_H_
