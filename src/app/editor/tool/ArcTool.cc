#include "ArcTool.h"


#include "SnapRequest.h"
#include "SnapTool.h"
#include "../../../core/Document.h"
#include "../../../render/RenderScene.h"
#include "objects/Objects.h"

namespace sketch = core::sketch;

ArcTool::ArcTool(core::Document& document, const app::SketchProjection& projection, SnapTool& snap,
                 OverlayModel& overlay)
    : IInteractionTool(), snapTool_(snap), overlay_(overlay), document_(document), projection_(projection)
{
}

void ArcTool::setMode(Mode mode)
{
    if (mode_ == mode)
    {
        return;
    }

    mode_ = mode;
    reset();
}

void ArcTool::reset()
{
    points_.clear();
    step_ = Step::WaitingFirstInput;
    overlay_.clearPreview();
    snapTool_.clearSnaps();
}

glm::dvec2 ArcTool::initSnap(const input::MouseMoveEvent& e, glm::dvec2 cursor)
{
    snapTool_.updateActiveFromPicker(e);


    snap::SnapRequest request{
        core::sketch::Vec2{cursor.x, cursor.y},
        snap::ActionType::Draw,
        snap::PrimitiveType::Arc,
    };

    switch (mode_)
    {
    case Mode::ThreePoints:
        if (step_ == Step::WaitingFirstInput)
        {
            request.drawState = snap::DrawState::Start;
        }
        else if (step_ == Step::WaitingSecondInput)
        {
            request.drawState = snap::DrawState::Body;
        }
        else if (step_ == Step::WaitingThirdInput)
        {
            request.drawState = snap::DrawState::End;

            if (Arc a = buildArcFromThreePoints(points_[0], points_[1], cursor); a.valid)
            {
                const sketch::Vec2 center = {a.cx, a.cy};
                const sketch::Vec2 start = {
                    a.cx + a.r * std::cos(a.startAngle),
                    a.cy + a.r * std::sin(a.startAngle)
                };
                const sketch::Vec2 end = {
                    a.cx + a.r * std::cos(a.endAngle),
                    a.cy + a.r * std::sin(a.endAngle)
                };

                request.geometryObject = core::sketch::Arc2{center, start, end};
            }
        }
        break;
    }

    snapTool_.snapVisual(request);

    if (!snapTool_.currentResult().empty)
    {
        cursor.x = snapTool_.currentResult().point.position.x;
        cursor.y = snapTool_.currentResult().point.position.y;
    }

    return cursor;
}

void ArcTool::onMouseMove(const input::MouseMoveEvent& e)
{
    const auto position = projection_.screenToSketch({e.x, e.y});
    if (!position)
    {
        return;
    }
    const auto cursor = initSnap(e, *position);

    switch (mode_)
    {
    case Mode::ThreePoints:
        if (step_ == Step::WaitingFirstInput)
        {
        }
        else if (step_ == Step::WaitingSecondInput)
        {
        }
        else if (step_ == Step::WaitingThirdInput)
        {
            Arc ca = buildArcFromThreePoints(points_[0], points_[1], cursor);
            if (ca.valid)
            {
                if (!overlay_.arcs_.empty())
                {
                    overlay_.arcs_[0].r = ca.r;
                    overlay_.arcs_[0].cx = ca.cx;
                    overlay_.arcs_[0].cy = ca.cy;
                    overlay_.arcs_[0].startAngle = ca.startAngle;
                    overlay_.arcs_[0].endAngle = ca.endAngle;
                }
                if (overlay_.points_.size() > 3)
                {
                    overlay_.points_[2].x = cursor.x;
                    overlay_.points_[2].y = cursor.y;
                    overlay_.points_[3].x = ca.cx;
                    overlay_.points_[3].y = ca.cy;
                }
            }
        }
        break;
    }
}

void ArcTool::onMouseButton(const input::MouseButtonEvent& e)
{
    if (!(e.button == input::MouseButton::Left && e.action == input::MouseButtonAction::Press))
    {
        return;
    }

    const auto position = projection_.screenToSketch({e.x, e.y});
    if (!position)
    {
        return;
    }
    glm::dvec2 cursor = *position;

    if (const auto currentSnap = snapTool_.currentResult(); !currentSnap.empty)
    {
        cursor = {currentSnap.point.position.x, currentSnap.point.position.y};
    }

    snapTool_.pushSnapResult();

    const auto takeChronological = [&](std::size_t snapCount)
    {
        std::vector<snap::SnapResult> snaps(snapCount);
        for (std::size_t i = 0; i < snapCount; ++i)
        {
            snaps[snapCount - 1 - i] = snapTool_.popSnapResult();
        }
        return snaps;
    };

    const auto applyArcSnaps = [&](core::sketch::EntityId arcId,
                                   const snap::SnapResult& startSnap,
                                   const snap::SnapResult& endSnap,
                                   const snap::SnapResult& bodySnap)
    {
        using core::sketch::SubElement;

        snapTool_.applySnapConstraint(startSnap,
                                      core::sketch::GeometryRef{arcId, SubElement::Start});
        snapTool_.applySnapConstraint(endSnap,
                                      core::sketch::GeometryRef{arcId, SubElement::End});
        snapTool_.applySnapConstraint(bodySnap,
                                      core::sketch::GeometryRef{arcId, SubElement::Whole});
    };

    switch (mode_)
    {
    case Mode::ThreePoints:
        if (step_ == Step::WaitingFirstInput)
        {
            points_.push_back(cursor);
            overlay_.points_.push_back(OverlayModel::Point(cursor.x, cursor.y));
            step_ = Step::WaitingSecondInput;
        }
        else if (step_ == Step::WaitingSecondInput)
        {
            points_.push_back(cursor);
            overlay_.points_.push_back(OverlayModel::Point(cursor.x, cursor.y));
            overlay_.points_.push_back(OverlayModel::Point(cursor.x, cursor.y));
            overlay_.points_.push_back(OverlayModel::Point(cursor.x, cursor.y));
            overlay_.arcs_.push_back(OverlayModel::Arc()); // just init
            step_ = Step::WaitingThirdInput;
        }
        else if (step_ == Step::WaitingThirdInput)
        {
            points_.push_back(cursor);

            Arc a = buildArcFromThreePoints(points_[0], points_[1], points_[2]);

            if (!a.valid)
            {
                reset();
                break;
            }

            sketch::Vec2 center = {a.cx, a.cy};
            sketch::Vec2 start = {
                a.cx + a.r * std::cos(a.startAngle),
                a.cy + a.r * std::sin(a.startAngle)
            };
            sketch::Vec2 end = {
                a.cx + a.r * std::cos(a.endAngle),
                a.cy + a.r * std::sin(a.endAngle)
            };

            const double dx0 = start.x - points_[0].x;
            const double dy0 = start.y - points_[0].y;
            const double dx2 = start.x - points_[2].x;
            const double dy2 = start.y - points_[2].y;
            const bool swapEnds =
                (dx2 * dx2 + dy2 * dy2) < (dx0 * dx0 + dy0 * dy0);

            const auto snaps = takeChronological(3);
            const auto& snapPoint0 = snaps[0];
            const auto& snapPoint1 = snaps[1];
            const auto& snapPoint2 = snaps[2];

            const auto& startSnap = swapEnds ? snapPoint2 : snapPoint0;
            const auto& endSnap   = swapEnds ? snapPoint0 : snapPoint2;
            const auto& bodySnap  = snapPoint1;

            auto arcResult = document_.sketch().addArc(center, start, end);
            const auto arcId = arcResult.value();

            applyArcSnaps(arcId, startSnap, endSnap, bodySnap);

            reset();

            document_.sketch().pushState(); // FOR UNDO/REDO
        }
        break;
    }
}

void ArcTool::onKey(const input::KeyEvent& e)
{
    (void)e;
}

bool ArcTool::cancel()
{
    if (points_.empty())
    {
        return {};
    }

    reset();
    return false;
}


ArcTool::Arc ArcTool::buildArcFromThreePoints(const glm::dvec2& p0, const glm::dvec2& p1, const glm::dvec2& p2)
{
    const double x0 = p0.x;
    const double y0 = p0.y;
    const double x1 = p1.x;
    const double y1 = p1.y;
    const double x2 = p2.x;
    const double y2 = p2.y;

    /*
        | x0 y0 1 |
    S = | x1 y1 1 |
        | x2 y2 1 |
    */

    const double det = x0 * (y1 - y2) + x1 * (y2 - y0) + x2 * (y0 - y1);

    // Points are (almost) collinear -> circle is undefined
    const double eps = 1e-10;
    if (std::fabs(det) < eps)
    {
        return {0, 0, 0, 0, 0, false};
    }

    /*

    (x0 - cx)^2 + (y0 - cy)^2 = r^2
    (x1 - cx)^2 + (y1 - cy)^2 = r^2
    (x2 - cx)^2 + (y2 - cy)^2 = r^2

    */

    // Precompute squared lengths: si = xi^2 + yi^2
    const double s0 = x0 * x0 + y0 * y0;
    const double s1 = x1 * x1 + y1 * y1;
    const double s2 = x2 * x2 + y2 * y2;

    /*
    Closed-form solution for circle center using determinants.

    These formulas come from solving the linear system derived
    from the circle equation.
    */

    const double cx = (s0 * (y1 - y2) + s1 * (y2 - y0) + s2 * (y0 - y1)) / (2.0 * det);

    const double cy = (s0 * (x2 - x1) + s1 * (x0 - x2) + s2 * (x1 - x0)) / (2.0 * det);

    // Radius
    const double r = std::hypot(x0 - cx, y0 - cy);

    // Normalize angle to [0, 2pi)
    auto normalizeAngle = [&](double a) -> double
    {
        constexpr double TAU = 2.0 * M_PI;
        a = std::fmod(a, TAU);
        if (a < 0.0)
        {
            a += TAU;
        }
        return a;
    };

    // Convert point to polar angle relative to circle center
    auto angleOf = [&](double x, double y) -> double { return normalizeAngle(std::atan2(y - cy, x - cx)); };

    const double a0 = angleOf(x0, y0);
    const double a1m = angleOf(x1, y1); // middle point
    const double a2 = angleOf(x2, y2);

    double startAngle;
    double endAngle;

    /*
    Check if 'angle' lies on the CCW arc from 'start' to 'end'.

    Handles wrap-around at 2pi:
    - If start <= end: simple interval [start, end]
    - If start > end: arc crosses 2pi -> angle >= start OR angle <= end
    */
    auto angleOnCCWArc = [&](double angle, double start, double end) -> bool
    {
        angle = normalizeAngle(angle);
        start = normalizeAngle(start);
        end = normalizeAngle(end);

        if (start <= end)
        {
            return angle >= start && angle <= end;
        }
        else
        {
            return angle >= start || angle <= end;
        }
    };

    /*
    There are two possible arcs between p0 and p2:
    - one passing through p1
    - the other going the opposite way

    We select the arc that contains p1.
    */
    if (angleOnCCWArc(a1m, a0, a2))
    {
        startAngle = a0;
        endAngle = a2;
    }
    else
    {
        startAngle = a2;
        endAngle = a0;
    }

    return {cx, cy, r, startAngle, endAngle, true};
}
