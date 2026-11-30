#ifndef OURPAINT_APPLICATION_CONSTRUCTION_TOOL_H_
#define OURPAINT_APPLICATION_CONSTRUCTION_TOOL_H_

#include <optional>
#include <span>

#include "IInteractionTool.h"

class OverlayModel;

namespace core
{
    namespace sketch
    {
        struct GeometryRef;
    }

    class Document;
}

class Cpu2dPicker;

namespace app
{
    class ConstraintLayout;

    class ConstructionTool : public IInteractionTool
    {
    public:
        ConstructionTool(core::Document& document,
                         OverlayModel& overlay,
                         Cpu2dPicker& picker,
                         const app::ConstraintLayout& constraintLayout);

        bool canToggle() const;
        void toggleSelection();

        void onMouseButton(const input::MouseButtonEvent& event) override;

        void onMouseMove(const input::MouseMoveEvent&) override
        {
        }

        void onKey(const input::KeyEvent&) override
        {
        }

        bool cancel() override { return false; }

    private:
        std::optional<bool> curveConstruction(core::sketch::GeometryRef ref) const;
        void toggleCurves(std::span<const core::sketch::GeometryRef> refs);


        OverlayModel& overlay_;
        core::Document& document_;
        Cpu2dPicker& picker_;
        const app::ConstraintLayout& constraintLayout_;
    };
} // namespace app

#endif
