#include <gtest/gtest.h>

#include <vector>
#include <algorithm>
#include <ranges>

#include "DocumentView.h"
#include "SnapSystem.h"

namespace {
using namespace core::sketch;

class PolylineDrawing : public testing::Test {
protected:
    void SetUp() override {
        view_.viewportController_.onResize({800, 600, 1.0f});
        view_.editorSession_.selectTool(ToolId::Polyline);
        view_.editorSession_.snapTool()->setSnapFlag(false);
    }

    void click(double x, double y, input::Modifiers modifiers = input::Modifiers::None) {
        view_.viewportController_.onMouseButton({x, y, input::MouseButton::Left, input::MouseButtonAction::Press, input::MouseButton::Left, modifiers});
    }

    core::Document document_;
    Sketch& sketch_ = document_.sketch();
    const app::ViewportStyle style_ = app::ViewportStyle::makeDefault();
    app::DocumentView view_{document_, 0, style_};
};

TEST_F(PolylineDrawing, RepeatedVertexKeepsChainAndShiftSegmentHasCoincidentStart) {
    click(100, 100);
    click(300, 100);
    click(300, 100);
    ASSERT_EQ(sketch_.entityCount(), 1U);
    click(310, 300, input::Modifiers::Shift);

    const auto lines = sketch_.lines();
    const auto joints = sketch_.constraints();
    ASSERT_TRUE(lines);
    ASSERT_TRUE(joints);
    ASSERT_EQ(lines.value().size(), 2U);
    ASSERT_EQ(joints.value().size(), 2U);

    const auto& first = lines.value()[0];
    const auto& second = lines.value()[1];
    const std::vector<GeometryRef> expected{{first.id, SubElement::End}, {second.id, SubElement::Start}};
    const auto joint = std::ranges::find_if(
        joints.value(),
        [](const auto& constraint)
        {
            return constraint.definition.type == ConstraintType::Coincident;
        });

    ASSERT_NE(joint, joints.value().end());
    EXPECT_EQ(joint->definition.refs, expected);
    const auto& segment = std::get<Line2>(second.geometry);
    EXPECT_NEAR(segment.start.x, segment.end.x, 1e-8);
    ASSERT_EQ(view_.overlay_.lines_.size(), 1U);
    EXPECT_FLOAT_EQ(view_.overlay_.lines_[0].x1, static_cast<float>(segment.end.x));
    EXPECT_FLOAT_EQ(view_.overlay_.lines_[0].y1, static_cast<float>(segment.end.y));

    view_.viewportController_.onKey({input::KeyCode::Escape, input::KeyAction::Press});
    EXPECT_TRUE(view_.overlay_.lines_.empty());
    click(500, 400);
    click(600, 400);
    EXPECT_EQ(sketch_.entityCount(), 3U);
    EXPECT_EQ(sketch_.constraintCount(), 2U);
}

TEST_F(PolylineDrawing, UndoAndRedoEndPendingChainAndRestoreOneSegmentAtATime) {
    click(100, 100);
    click(300, 100);
    click(300, 300);

    view_.viewportController_.onKey({input::KeyCode::Z, input::KeyAction::Press, input::Modifiers::Ctrl});
    EXPECT_EQ(sketch_.entityCount(), 1U);
    EXPECT_EQ(sketch_.constraintCount(), 0U);
    EXPECT_TRUE(view_.overlay_.lines_.empty());
    click(500, 400);
    EXPECT_EQ(sketch_.entityCount(), 1U);

    view_.viewportController_.onKey({input::KeyCode::Z, input::KeyAction::Press, input::Modifiers::Ctrl | input::Modifiers::Shift});
    EXPECT_EQ(sketch_.entityCount(), 2U);
    EXPECT_EQ(sketch_.constraintCount(), 1U);
    EXPECT_TRUE(view_.overlay_.lines_.empty());

    click(500, 400);
    view_.editorSession_.selectTool(ToolId::Line);
    click(600, 400);
    EXPECT_EQ(sketch_.entityCount(), 2U);
    click(700, 400);
    EXPECT_EQ(sketch_.entityCount(), 3U);
    EXPECT_EQ(sketch_.constraintCount(), 1U);
    EXPECT_TRUE(view_.overlay_.lines_.empty());
}
TEST_F(PolylineDrawing, EndpointSnapCreatesCoincidenceInTopAndTiltedViews) {
    for (const bool tilted : {false, true}) {
        core::Document document;
        app::DocumentView view{document, 0, style_};
        auto& sketch = document.sketch();
        view.viewportController_.onResize({800, 600, 2.0f});
        view.camera3D_.setStandardView(render::StandardView::Top);
        if (tilted) {
            view.camera3D_.orbit(25, -30);
        }
        const auto& projection = view.editorSession_.projection();
        const auto sourceStart = projection.screenToSketch({200, 300});
        const auto sourceEnd = projection.screenToSketch({400, 300});
        ASSERT_TRUE(sourceStart);
        ASSERT_TRUE(sourceEnd);
        const auto source = sketch.addLine({sourceStart->x, sourceStart->y}, {sourceEnd->x, sourceEnd->y});
        ASSERT_TRUE(source);
        view.editorSession_.selectTool(ToolId::Line);
        const auto click = [&](double x, double y) {
            view.viewportController_.onMouseButton({x, y, input::MouseButton::Left, input::MouseButtonAction::Press, input::MouseButton::Left});
        };
        click(406, 304);
        click(580, 420);

        const auto lines = sketch.lines();
        const auto constraints = sketch.constraints();
        ASSERT_TRUE(lines);
        ASSERT_TRUE(constraints);
        ASSERT_EQ(lines.value().size(), 2U);
        const auto added = std::ranges::find_if(lines.value(), [&](const auto& line) { return line.id != source.value(); });
        ASSERT_NE(added, lines.value().end());
        const auto& segment = std::get<Line2>(added->geometry);
        EXPECT_NEAR(segment.start.x, sourceEnd->x, 1e-6);
        EXPECT_NEAR(segment.start.y, sourceEnd->y, 1e-6);
        const std::vector<GeometryRef> expected{{added->id, SubElement::Start}, {source.value(), SubElement::End}};
        EXPECT_TRUE(std::ranges::any_of(constraints.value(), [&](const auto& constraint) {
            return constraint.definition.type == ConstraintType::Coincident &&
                   std::ranges::is_permutation(constraint.definition.refs, expected);
        }));
    }
}

class SnapGuideDrawing : public testing::Test {
protected:
    void SetUp() override {
        view_.viewportController_.onResize({800, 600, 1.0f});
        view_.camera3D_.setStandardView(render::StandardView::Top);
    }

    Vec2 at(double x, double y) const {
        const auto xy = view_.editorSession_.projection().screenToSketch({x, y}).value();
        return {xy.x, xy.y};
    }

    core::Document document_;
    const app::ViewportStyle style_ = app::ViewportStyle::makeDefault();
    app::DocumentView view_{document_, 0, style_};
    app::SketchPrimitives primitives_{document_.sketch(), view_.camera3D_};
    Cpu3dPicker picker_{primitives_};
    const snap::SnapSystem snap_{document_.sketch(), view_.editorSession_.projection(), picker_};
};

TEST_F(SnapGuideDrawing, DisplaysGuideToSnappedEndpointPastStartProjection) {
    const auto source = document_.sketch().addPoint(at(120, 400));
    ASSERT_TRUE(source);
    snap::SnapRequest request{at(570, 405), snap::ActionType::Draw, snap::PrimitiveType::Line, snap::DrawState::End};
    request.geometryObject = Line2{at(180, 160), request.cursor};
    request.activeObjects = {{source.value(), SubElement::Whole}};

    const auto result = snap_.getSnapCandidates(request);
    ASSERT_TRUE(result);
    ASSERT_EQ(result->raysSnap.firstRaySnap.type, snap::TypeRays::HorizontalRay);
    EXPECT_NEAR(result->point.position.x, at(570, 400).x, 1e-6);
    EXPECT_NEAR(result->raysSnap.firstRaySnap.ray.end.x, result->point.position.x, 1e-6);
    EXPECT_NEAR(result->raysSnap.firstRaySnap.ray.end.y, result->point.position.y, 1e-6);
}

TEST_F(SnapGuideDrawing, ExactIntersectionBeatsCloserSingleRayOnlyWithinCaptureRadius) {
    const auto horizontal = document_.sketch().addPoint(at(250, 300));
    const auto vertical = document_.sketch().addPoint(at(500, 200));
    ASSERT_TRUE(horizontal);
    ASSERT_TRUE(vertical);
    snap::SnapRequest request{at(492, 300), snap::ActionType::Draw, snap::PrimitiveType::Point, snap::DrawState::Start};
    request.activeObjects = {{horizontal.value(), SubElement::Whole}, {vertical.value(), SubElement::Whole}};

    const auto paired = snap_.getSnapCandidates(request);
    ASSERT_TRUE(paired);
    const auto expected = at(500, 300);
    EXPECT_NEAR(paired->point.position.x, expected.x, 1e-6);
    EXPECT_NEAR(paired->point.position.y, expected.y, 1e-6);
    for (const auto& ray : {paired->raysSnap.firstRaySnap, paired->raysSnap.secondRaySnap}) {
        EXPECT_NE(ray.type, snap::TypeRays::None);
        EXPECT_NEAR(ray.ray.end.x, expected.x, 1e-6);
        EXPECT_NEAR(ray.ray.end.y, expected.y, 1e-6);
    }

    request.cursor = at(480, 300);
    const auto single = snap_.getSnapCandidates(request);
    ASSERT_TRUE(single);
    EXPECT_EQ(single->raysSnap.firstRaySnap.type, snap::TypeRays::HorizontalRay);
    EXPECT_EQ(single->raysSnap.secondRaySnap.type, snap::TypeRays::None);
    EXPECT_NEAR(single->point.position.x, request.cursor.x, 1e-6);
}

TEST_F(SnapGuideDrawing, ExteriorTangentToArcOrCircleSnapsOnBothSidesOfLineStart) {
    for (const bool useArc : {false, true}) {
        SCOPED_TRACE(testing::Message() << "source is arc: " << useArc);
        auto& sketch = document_.sketch();
        const auto center = at(350, 380);
        const auto radius = at(450, 380).x - center.x;
        ASSERT_GT(radius, 0.0);
        const auto source = useArc
            ? sketch.addArc(center, {center.x + radius, center.y}, {center.x - radius, center.y})
            : sketch.addCircle(center, radius);
        ASSERT_TRUE(source);
        const Vec2 contact{center.x + 0.6 * radius, center.y + 0.8 * radius};
        const Vec2 direction{0.8 * radius, -0.6 * radius};
        const Vec2 anchor{contact.x + direction.x, contact.y + direction.y};

        for (const double factor : {0.5, 1.5}) {
            SCOPED_TRACE(testing::Message() << "tangent parameter from contact: " << factor);
            const Vec2 expected{contact.x + factor * direction.x, contact.y + factor * direction.y};
            snap::SnapRequest request{expected, snap::ActionType::Draw, snap::PrimitiveType::Line, snap::DrawState::End};
            request.geometryObject = Line2{anchor, request.cursor};
            request.activeObjects = {{source.value(), SubElement::Whole}};
            const auto result = snap_.getSnapCandidates(request);
            ASSERT_TRUE(result);
            EXPECT_EQ(result->directionSnap.kind, snap::DirectionSnapTypes::Tangent);
            EXPECT_EQ(result->directionSnap.object.entity, source.value());
            EXPECT_NEAR(result->point.position.x, expected.x, 1e-6);
            EXPECT_NEAR(result->point.position.y, expected.y, 1e-6);
        }
        ASSERT_TRUE(sketch.removeEntity(source.value()));
    }
}

TEST_F(SnapGuideDrawing, ArcBisectorStartsAtCenterAndFollowsActualSweep) {
    auto& sketch = document_.sketch();
    const auto center = at(390, 370);
    const auto radius = at(480, 370).x - center.x;
    ASSERT_GT(radius, 0.0);
    constexpr double diagonal = 0.7071067811865476;

    for (const bool semicircle : {false, true}) {
        SCOPED_TRACE(testing::Message() << "semicircle: " << semicircle);
        const Vec2 start = semicircle ? Vec2{center.x + diagonal * radius, center.y - diagonal * radius}
                                      : Vec2{center.x + radius, center.y};
        const Vec2 end = semicircle ? Vec2{center.x - diagonal * radius, center.y + diagonal * radius}
                                    : Vec2{center.x, center.y - radius};
        const double dx = (semicircle ? diagonal : -diagonal) * radius;
        const double dy = diagonal * radius;
        const auto arc = sketch.addArc(center, start, end);
        ASSERT_TRUE(arc);

        for (const double factor : {1.0, 1.15}) {
            const Vec2 expected{center.x + factor * dx, center.y + factor * dy};
            snap::SnapRequest request{expected, snap::ActionType::Draw, snap::PrimitiveType::Point, snap::DrawState::Start};
            request.activeObjects = {{arc.value(), SubElement::Whole}};
            const auto result = snap_.getSnapCandidates(request);
            ASSERT_TRUE(result);
            const auto& first = result->raysSnap.firstRaySnap;
            const auto& second = result->raysSnap.secondRaySnap;
            const auto& bisector = first.type == snap::TypeRays::ArcMidpointRay ? first : second;
            ASSERT_EQ(bisector.type, snap::TypeRays::ArcMidpointRay);
            if (factor == 1.0) {
                EXPECT_EQ(result->pointSnap.kind, snap::PointSnapTypes::Midpoint);
                EXPECT_EQ(result->pointSnap.firstObject, (GeometryRef{arc.value(), SubElement::Whole}));
            } else {
                EXPECT_EQ(result->pointSnap.kind, snap::PointSnapTypes::None);
            }
            EXPECT_EQ(bisector.sourceObject.entity, arc.value());
            EXPECT_NEAR(bisector.ray.start.x, center.x, 1e-6);
            EXPECT_NEAR(bisector.ray.start.y, center.y, 1e-6);
            EXPECT_NEAR(bisector.ray.end.x, expected.x, 1e-6);
            EXPECT_NEAR(bisector.ray.end.y, expected.y, 1e-6);
        }
        ASSERT_TRUE(sketch.removeEntity(arc.value()));
    }
}

TEST_F(SnapGuideDrawing, ArcMidpointSnapUsesExistingArcMidpointConstraint) {
    auto& sketch = document_.sketch();
    const auto center = at(380, 360);
    const auto radius = at(470, 360).x - center.x;
    const auto arc = sketch.addArc(center, {center.x + radius, center.y}, {center.x, center.y + radius});
    ASSERT_TRUE(arc);
    constexpr double diagonal = 0.7071067811865476;
    const Vec2 middle{center.x + radius * diagonal, center.y + radius * diagonal};
    snap::SnapRequest request{middle, snap::ActionType::Draw, snap::PrimitiveType::Point, snap::DrawState::Start};
    auto* tool = view_.editorSession_.snapTool();
    tool->snapVisual(request);
    const auto result = tool->currentResult();
    ASSERT_EQ(result.pointSnap.kind, snap::PointSnapTypes::Midpoint);
    EXPECT_EQ(result.raysSnap.firstRaySnap.type, snap::TypeRays::None);
    EXPECT_EQ(result.raysSnap.secondRaySnap.type, snap::TypeRays::None);

    const auto& feedback = view_.overlay_.snapFeedback();
    ASSERT_TRUE(feedback);
    EXPECT_EQ(feedback->glyph, app::SnapGlyph::Midpoint);
    ASSERT_EQ(feedback->guides.size(), 1U);
    EXPECT_EQ(feedback->guides.front().extent, app::SnapGuideExtent::Segment);
    EXPECT_NEAR(feedback->guides.front().line.start.x, center.x, 1e-6);
    EXPECT_NEAR(feedback->guides.front().line.start.y, center.y, 1e-6);
    EXPECT_NEAR(feedback->guides.front().line.end.x, middle.x, 1e-6);
    EXPECT_NEAR(feedback->guides.front().line.end.y, middle.y, 1e-6);

    const auto point = sketch.addPoint(middle);
    ASSERT_TRUE(point);
    ASSERT_TRUE(tool->applySnapConstraint(result, {point.value(), SubElement::Whole}));
    const auto constraints = sketch.constraints();
    ASSERT_TRUE(constraints);
    ASSERT_EQ(constraints.value().size(), 1U);
    EXPECT_EQ(constraints.value().front().definition.type, ConstraintType::Midpoint);
}
}  // namespace
