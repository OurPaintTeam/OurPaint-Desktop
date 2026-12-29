#include "NurbsTool.h"

#include <iostream>

#include "SnapTool.h"
#include "Document.h"
#include "objects/Objects.h"

NurbsTool::NurbsTool(core::Document& document, const app::SketchProjection& projection, SnapTool& snap, OverlayModel& overlay)
    : IInteractionTool(), snapTool_(snap), overlay_(overlay), document_(document), projection_(projection)
{
}

void NurbsTool::onMouseMove(const input::MouseMoveEvent& e)
{
    snapTool_.updateActiveFromPicker(e);

    const auto position = projection_.screenToSketch({e.x, e.y});
    if (!position)
    {
        return;
    }
    glm::dvec2 cursor = *position;

    snap::SnapRequest request{
        core::sketch::Vec2{cursor.x, cursor.y},
        snap::ActionType::Draw,
        snap::PrimitiveType::Nurbs
    };


        request.drawState = snap::DrawState::Control;

        core::sketch::NurbsCurve2 nc;
        nc.degree = degree;
        for (const auto& p : points_)
        {
            nc.controlPoints.push_back({{p.x, p.y}});
        }
        nc.controlPoints.push_back({{cursor.x, cursor.y}});
        nc.weights.assign(nc.controlPoints.size(), 1.0);

        if (nc.controlPoints.size() > nc.degree)
        {
            nc.knots.assign(nc.degree + 1, 0.0);
            const size_t spans = nc.controlPoints.size() - nc.degree;
            for (size_t i = 1; i < spans; ++i)
            {
                nc.knots.push_back(static_cast<double>(i) / static_cast<double>(spans));
            }
            nc.knots.insert(nc.knots.end(), nc.degree + 1, 1.0);

            request.geometryObject = nc;
        }

    snapTool_.snapVisual(request);

    if (!snapTool_.currentResult().empty)
    {
        cursor.x = snapTool_.currentResult().point.position.x;
        cursor.y = snapTool_.currentResult().point.position.y;
    }
}

void NurbsTool::onMouseButton(const input::MouseButtonEvent& e)
{
    if (e.button == input::MouseButton::Left && e.action == input::MouseButtonAction::Press)
    {
        const auto position = projection_.screenToSketch({e.x, e.y});
        if (!position)
        {
            return;
        }
        const auto v = *position;
        points_.push_back(v);

        overlay_.nurbs_.clear();

        overlay_.points_.push_back(OverlayModel::Point(v.x, v.y));
        if (points_.size() > degree)
        {
            overlay_.nurbs_.push_back({currentCurve()});
        }
    }
}

core::sketch::NurbsCurve2 NurbsTool::currentCurve() const
{
    core::sketch::NurbsCurve2 nc;
    nc.degree = degree;
    for (const auto& p : points_)
    {
        nc.controlPoints.push_back({{p.x, p.y}});
    }
    nc.weights.assign(points_.size(), 1.0);

    // Open uniform knots with degree + 1 copies at each end.
    nc.knots.assign(nc.degree + 1, 0.0);
    const size_t spans = points_.size() - nc.degree;
    for (size_t i = 1; i < spans; ++i)
    {
        nc.knots.push_back(static_cast<double>(i) / static_cast<double>(spans));
    }
    nc.knots.insert(nc.knots.end(), nc.degree + 1, 1.0);
    return nc;
}

void NurbsTool::onKey(const input::KeyEvent& e)
{
    if (e.action != input::KeyAction::Press || e.key != input::KeyCode::Enter || e.isAutoRepeat)
    {
        return;
    }
    if (points_.size() <= degree)
    {
        std::cerr << "A cubic NURBS curve needs at least four control points.\n";
        return;
    }

    const auto added = document_.sketch().addEntity(currentCurve());
    if (!added)
    {
        std::cerr << "Cannot add NURBS curve: " << added.error().message << '\n';
        return;
    }
    points_.clear();
    overlay_.clear();

    document_.sketch().pushState(); // FOR UNDO/REDO
    return;
}

bool NurbsTool::cancel()
{
    const bool handled = !points_.empty();
    points_.clear();
    overlay_.clear();
    return false;
}
