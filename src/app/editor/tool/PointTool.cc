#include "PointTool.h"

#include <iostream>

#include "SnapTool.h"
#include "../../../core/Document.h"

PointTool::PointTool(core::Document& document, render::Camera2D& camera, SnapTool& snap)
    : IInteractionTool(), snapTool_(snap), camera_(camera), document_(document)
{
}

void PointTool::onMouseMove(const input::MouseMoveEvent& e)
{
    // SNAP
    snapTool_.updateActiveFromPicker(e);
    glm::dvec2 v = camera_.screenLogicalToWorld({e.x, e.y});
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

    glm::dvec2 v = camera_.screenLogicalToWorld({e.x, e.y});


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
