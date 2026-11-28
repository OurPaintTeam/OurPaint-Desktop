#ifndef OURPAINT_APPLICATION_ARC_TOOL_H_
#define OURPAINT_APPLICATION_ARC_TOOL_H_

#include "../../../core/Document.h"
#include "../../../render/Camera2D.h"
#include "../pick/Cpu2dPicker.h"
#include "../OverlayModel.h"
#include "IInteractionTool.h"

namespace app { class ConstraintLayout; }

class ArcTool : public IInteractionTool {
public:
    enum class Mode {
        ThreePoints
    };

public:
    explicit ArcTool(Document& document,
                     render::Camera2D& camera,
                     snap::SnapSystem& snap,
                     Cpu2dPicker& picker,
                     OverlayModel& overlay,
                     const app::ConstraintLayout& constraintLayout
                     );

    void setMode(Mode mode);

    void onMouseMove(const input::MouseMoveEvent& e) override;
    void onMouseButton(const input::MouseButtonEvent& e) override;
    void onKey(const input::KeyEvent& e) override;
    bool cancel() override;

private:
    glm::dvec2 screenToWorld(double x, double y) const;
    void reset();
    glm::dvec2 initSnap(const input::MouseMoveEvent& e);


    struct Arc {
        double cx, cy, r;
        double startAngle, endAngle;
        bool valid;
    };

    static Arc buildArcFromThreePoints(const glm::dvec2& p0, const glm::dvec2& p1, const glm::dvec2& p2);

private:
    enum class Step {
        WaitingFirstInput,
        WaitingSecondInput,
        WaitingThirdInput
    };

    Mode mode_ = Mode::ThreePoints;
    Step step_ = Step::WaitingFirstInput;

    std::vector<glm::dvec2> points_;

    snap::SnapResult firstSnap_;
    snap::SnapResult secondSnap_;
    snap::SnapResult thirdSnap_;


};

#endif // ! OURPAINT_APPLICATION_ARC_TOOL_H_
