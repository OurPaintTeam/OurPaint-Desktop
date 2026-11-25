#ifndef OURPAINT_APPLICATION_CUBIC_BEZIER_TOOL_H_
#define OURPAINT_APPLICATION_CUBIC_BEZIER_TOOL_H_

#include <vector>

#include "../../../core/DocumentManager.h"
#include "../../../render/Camera2D.h"
#include "../../../render/RenderScene.h"
#include "../OverlayModel.h"
#include "IInteractionTool.h"
#include "constraints/ConstraintLayout.h"

class NurbsTool : public IInteractionTool {
public:
    explicit NurbsTool(core::Document& document, render::Camera2D& camera, snap::SnapSystem& snap, OverlayModel& overlay, Cpu2dPicker& picker,
                     const app::ConstraintLayout& constraintLayout);

    void onMouseMove(const input::MouseMoveEvent& e) override;
    void onMouseButton(const input::MouseButtonEvent& e) override;
    void onKey(const input::KeyEvent& e) override;
    bool cancel() override;

private:
    unsigned int degree = 3;
    std::vector<glm::dvec2> points_;
};

#endif // ! OURPAINT_APPLICATION_CUBIC_BEZIER_TOOL_H_
