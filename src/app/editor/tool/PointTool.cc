#include "PointTool.h"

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
    if (e.button != input::MouseButton::Left ||
        e.action != input::MouseButtonAction::Press)
    {
        return;
    }

    const auto position = projection_.screenToSketch({e.x, e.y});
    if (!position)
    {
        return;
    }
    auto point = *position;
    snap::SnapRequest request{
        core::sketch::Vec2{point.x, point.y}, snap::ActionType::Draw, snap::PrimitiveType::Point, snap::DrawState::Start
    };
    snapTool_.snapVisual(request);

    const auto snap = snapTool_.pushSnapResult();

    if (!snap.empty)
    {
        point = {
            snap.point.position.x,
            snap.point.position.y
        };
    }

    auto& sketch = document_.sketch();

    const auto addResult = sketch.addPoint({point.x, point.y});

    if (!addResult)
    {
        return;
    }

    const auto newPointId = addResult.value();

    if (!snap.empty)
    {
        const core::sketch::GeometryRef ref{
            newPointId,
            core::sketch::SubElement::Whole
        };

        if (snapTool_.applySnapConstraint(snap, ref)){};
    }

    document_.sketch().pushState(); // FOR UNDO/REDO
}

void PointTool::onKey(const input::KeyEvent& e) { (void)e; }

bool PointTool::cancel() { return false; }
