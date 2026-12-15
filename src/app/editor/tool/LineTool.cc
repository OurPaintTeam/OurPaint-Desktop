#include "LineTool.h"

#include <cmath>
#include <iostream>

#include "Document.h"
#include "SnapTool.h"
#include "objects/Objects.h"

LineTool::LineTool(core::Document& document, const app::SketchProjection& projection, SnapTool& snap, OverlayModel& overlay)
    : IInteractionTool(), snapTool_(snap), overlay_(overlay), document_(document), projection_(projection)
{
}

void LineTool::beginSegmentPreview(glm::dvec2 start)
{
    firstPoint_ = start;
    state_ = State::WaitingSecondPoint;
    snapTool_.snapVisualClear();
    overlay_.clearPreview();
    overlay_.points_.emplace_back(start.x, start.y);
    overlay_.points_.emplace_back(start.x, start.y);
    overlay_.lines_.emplace_back(start.x, start.y, start.x, start.y);
}

glm::dvec2 LineTool::updateCursor(glm::dvec2 cursor, input::Modifiers modifiers)
{
    cursor = applyShiftConstraint(cursor, modifiers);

    snap::SnapRequest request{
        {cursor.x, cursor.y}, snap::ActionType::Draw,
        snap::PrimitiveType::Line, snap::DrawState::Start
    };

    if (state_ == State::WaitingSecondPoint)
    {
        request.drawState = snap::DrawState::End;
        request.anchors.push_back(
            {
                core::sketch::Vec2{firstPoint_.x, firstPoint_.y},
                snap::AnchorRole::Start
            }
        );
    }
    request.activeObjects = snapTool_.activeObjects_;

    snapTool_.snapVisual(request);

    cursorPoint_ = cursor;
    if (!snapTool_.snap_results_.empty)
    {
        cursorPoint_.x = snapTool_.snap_results_.point.position.x;
        cursorPoint_.y = snapTool_.snap_results_.point.position.y;
    }

    return updatePreview();
}

glm::dvec2 LineTool::updatePreview()
{
    glm::dvec2 cursor = cursorPoint_;
    if (state_ == State::WaitingSecondPoint)
    {
        overlay_.lines_[0].x2 = cursor.x;
        overlay_.lines_[0].y2 = cursor.y;
        overlay_.points_[0].x = cursor.x;
        overlay_.points_[0].y = cursor.y;
    }
    return cursor;
}

glm::dvec2 LineTool::applyShiftConstraint(glm::dvec2 cursor, input::Modifiers modifiers) const
{
    if (state_ != State::WaitingSecondPoint)
    {
        return cursor;
    }
    if (!input::has_flag(modifiers, input::Modifiers::Shift))
    {
        return cursor;
    }

    const glm::dvec2 delta = cursor - firstPoint_;
    if (std::abs(delta.x) > std::abs(delta.y))
    {
        cursor.y = firstPoint_.y;
    }
    else
    {
        cursor.x = firstPoint_.x;
    }

    return cursor;
}

void LineTool::onMouseMove(const input::MouseMoveEvent& e)
{
    if (const auto point = projection_.screenToSketch({e.x, e.y}))
    {
        snapTool_.updateActiveFromPicker(e);
        updateCursor(*point, e.modifiers);
    }
}

void LineTool::onMouseButton(const input::MouseButtonEvent& e)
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
    glm::dvec2 point = updateCursor(*position, e.modifiers);

    const auto currentSnap = snapTool_.snap_results_;

    if (!currentSnap.empty)
    {
        point = {currentSnap.point.position.x, currentSnap.point.position.y};
        if (state_ == State::WaitingFirstPoint)
        {
            firstSnap_ = currentSnap;
        }
    }

    if (state_ == State::WaitingFirstPoint)
    {
        beginSegmentPreview(point);
        return;
    }

    if (subTool_ == ToolId::Polyline && point == firstPoint_)
    {
        return;
    }

    auto& sketch = document_.sketch();
    const auto addResult = sketch.addLine({firstPoint_.x, firstPoint_.y}, {point.x, point.y});
    if (!addResult)
    {
        cancel();
        return;
    }

    const auto lineId = addResult.value();
    const core::sketch::GeometryRef startRef{lineId, core::sketch::SubElement::Start};
    const core::sketch::GeometryRef endRef{lineId, core::sketch::SubElement::End};

    if (!previousEnd_ && !firstSnap_.empty) { snapTool_.applySnapConstraint(firstSnap_, startRef); }
    if (!currentSnap.empty)
    {
        snapTool_.applySnapConstraint(currentSnap, endRef);
    }
    else if (input::has_flag(e.modifiers, input::Modifiers::Shift))
    {
        if (point.y == firstPoint_.y && point.x != firstPoint_.x)
        {
            sketch.addConstraint({
                .type = core::sketch::ConstraintType::Horizontal,
                .refs = {{lineId, core::sketch::SubElement::Whole}}
            });
        }
        else if (point.x == firstPoint_.x && point.y != firstPoint_.y)
        {
            sketch.addConstraint({
                .type = core::sketch::ConstraintType::Vertical,
                .refs = {{lineId, core::sketch::SubElement::Whole}}
            });
        }
    }

    if (previousEnd_)
    {
        const auto joint = sketch.addConstraint({
            .type = core::sketch::ConstraintType::Coincident, .refs = {*previousEnd_, startRef}
        });
        if (!joint || !joint.value().constraint)
        {
            const auto removed = sketch.removeEntity(lineId);
            if (!removed)
            {
                std::cerr << "Could not roll back polyline segment: " << removed.error().message << '\n';
                cancel();
            }
            return;
        }
    }

    sketch.pushState();
    if (subTool_ == ToolId::Polyline)
    {
        const auto end = sketch.pointPosition(endRef);
        if (end)
        {
            previousEnd_ = endRef;
            beginSegmentPreview({end.value().x, end.value().y});
            return;
        }
    }
    cancel();
}

void LineTool::onKey(const input::KeyEvent& e)
{
    if (state_ == State::WaitingSecondPoint && e.action != input::KeyAction::Repeat)
    {
        updateCursor(cursorPoint_, e.modifiers);
    }
}

bool LineTool::cancel()
{
    snapTool_.snapVisualClear();
    overlay_.clearPreview();

    if (state_ == State::WaitingSecondPoint)
    {
        overlay_.clearPreview();
        state_ = State::WaitingFirstPoint;
        firstSnap_ = {};
        previousEnd_.reset();
        return true;
    }
    return false;
}

void LineTool::setSubToolType(ToolId subTool)
{
    subTool_ = subTool;
}
