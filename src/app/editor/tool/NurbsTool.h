#ifndef OURPAINT_APPLICATION_CUBIC_BEZIER_TOOL_H_
#define OURPAINT_APPLICATION_CUBIC_BEZIER_TOOL_H_

#include <vector>

#include "../../../core/DocumentManager.h"
#include "SketchProjection.h"
#include "../../../render/RenderScene.h"
#include "../OverlayModel.h"
#include "IInteractionTool.h"
#include "constraints/ConstraintLayout.h"

class SnapTool;

class NurbsTool : public IInteractionTool
{
public:
    explicit NurbsTool(core::Document& document, const app::SketchProjection& projection, SnapTool& snap, OverlayModel& overlay);

    void onMouseMove(const input::MouseMoveEvent& e) override;
    void onMouseButton(const input::MouseButtonEvent& e) override;
    void onKey(const input::KeyEvent& e) override;
    bool cancel() override;

private:
    core::sketch::NurbsCurve2 currentCurve() const;
    static constexpr int degree = 3;
    std::vector<glm::dvec2> points_;

    SnapTool& snapTool_;
    OverlayModel& overlay_;
    core::Document& document_;
    const app::SketchProjection& projection_;
};

#endif // ! OURPAINT_APPLICATION_CUBIC_BEZIER_TOOL_H_
