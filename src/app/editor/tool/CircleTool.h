#ifndef OURPAINT_APPLICATION_CIRCLE_TOOL_H_
#define OURPAINT_APPLICATION_CIRCLE_TOOL_H_

#include <glm/glm.hpp>
#include <optional>
#include <vector>

#include "../../../render/Camera2D.h"
#include "../pick/Cpu2dPicker.h"
#include "../OverlayModel.h"
#include "Document.h"
#include "IInteractionTool.h"
#include "SnapTool.h"

namespace app
{
    class ConstraintLayout;
}

class CircleTool : public IInteractionTool
{
public:
    enum class Mode
    {
        CenterRadius,
        CenterDiameter,
        DiameterTwoPoints,
        ThreePoints,
        TangentTwoObjectsRadius,
        TangentThreeObjects
    };

public:
    explicit CircleTool(core::Document& document, render::Camera2D& camera, SnapTool& snap, Cpu2dPicker& picker,
                        OverlayModel& overlay);

    void setMode(Mode mode);

    void onMouseMove(const input::MouseMoveEvent& e) override;
    void onMouseButton(const input::MouseButtonEvent& e) override;
    void onKey(const input::KeyEvent& e) override;
    bool cancel() override;

private:
    enum class Step
    {
        WaitingFirstInput,
        WaitingSecondInput,
        WaitingThirdInput
    };

private:
    glm::dvec2 screenToWorld(double x, double y) const;
    void reset();

    struct Circle
    {
        double cx;
        double cy;
        double r;
    };

    static std::optional<Circle> buildCircleFromThreePoints(const glm::dvec2& p0, const glm::dvec2& p1,
                                                            const glm::dvec2& p2);
    core::sketch::Result<core::sketch::EntityId> pushCircleToModel(const Circle& c) const;
    glm::dvec2 initSnap(const input::MouseMoveEvent& e) const;

private:
    Mode mode_ = Mode::CenterRadius;
    Step step_ = Step::WaitingFirstInput;

    std::vector<glm::dvec2> points_;
    std::vector<sketch::EntityId> objects_;

    snap::SnapResult firstSnap_;
    snap::SnapResult secondSnap_;
    snap::SnapResult thirdSnap_;

    SnapTool& snapTool_;
    OverlayModel& overlay_;
    Document& document_;
    Cpu2dPicker& picker_;
    render::Camera2D& camera_;
};

#endif // ! OURPAINT_APPLICATION_CIRCLE_TOOL_H_
