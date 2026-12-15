#include "PointTool.h"

#include <iostream>

#include "SnapTool.h"
#include "../../../core/Document.h"

PointTool::PointTool(core::Document& document, const app::SketchProjection& projection, SnapTool& snap)
    : IInteractionTool(), snapTool_(snap), projection_(projection), document_(document)
{
}

void PointTool::onMouseMove(const input::MouseMoveEvent& e)
{
    // SNAP
    snapTool_.updateActiveFromPicker(e);
    const auto position = projection_.screenToSketch({e.x, e.y});
    if (!position)
    {
        return;
    }
    const auto v = *position;
    snap::SnapRequest request{
        core::sketch::Vec2{v.x, v.y}, snap::ActionType::Draw, snap::PrimitiveType::Point, snap::DrawState::Start
    };
    snapTool_.snapVisual(request);
}

void PointTool::onMouseButton(const input::MouseButtonEvent& e)
{
    if (e.button != input::MouseButton::Left || e.action != input::MouseButtonAction::Press)
    {
        return;
    }

    const auto position = projection_.screenToSketch({e.x, e.y});
    if (!position)
    {
        return;
    }
    const auto v = *position;


    auto addResult = document_.sketch().addPoint({v.x, v.y});
    if (!addResult)
    {
        std::cout << "addPoint failed\n";
        return;
    }
    const auto newPointId = addResult.value();

    if (!snapTool_.snap_results_.empty)
    {
        if (const core::sketch::GeometryRef ref{newPointId, core::sketch::SubElement::Whole};
            snapTool_.applySnapConstraint(snapTool_.snap_results_, ref))
        {
        }
    }

    document_.sketch().pushState(); // FOR UNDO/REDO
}

void PointTool::onKey(const input::KeyEvent& e) { (void)e; }

bool PointTool::cancel() { return false; }
