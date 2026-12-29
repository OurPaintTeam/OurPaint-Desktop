#include <gtest/gtest.h>

#include <vector>
#include <algorithm>
#include <ranges>

#include "DocumentView.h"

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
TEST(SnapConstraints, CenterPairsCreateConcentricForCirclesAndArcs) {
    for (const bool sourceIsArc : {false, true}) {
        for (const bool targetIsArc : {false, true}) {
            SCOPED_TRACE(testing::Message() << "source is arc: " << sourceIsArc << ", target is arc: " << targetIsArc);
            core::Document document;
            const auto style = app::ViewportStyle::makeDefault();
            app::DocumentView view{document, 0, style};
            auto& sketch = document.sketch();
            const auto source = sourceIsArc ? sketch.addArc({0, 0}, {2, 0}, {0, 2}) : sketch.addCircle({0, 0}, 2);
            const auto target = targetIsArc ? sketch.addArc({0, 0}, {5, 0}, {0, 5}) : sketch.addCircle({0, 0}, 5);
            ASSERT_TRUE(source);
            ASSERT_TRUE(target);

            snap::SnapResult result;
            result.empty = false;
            result.pointSnap = {snap::PointSnapTypes::Center, {source.value(), SubElement::Center}};
            ASSERT_TRUE(view.editorSession_.snapTool()->applySnapConstraint(result, {target.value(), SubElement::Center}));
            const auto constraints = sketch.constraints();
            ASSERT_TRUE(constraints);
            ASSERT_EQ(constraints.value().size(), 1U);
            const auto& definition = constraints.value().front().definition;
            EXPECT_EQ(definition.type, ConstraintType::Concentric);
            const std::vector<GeometryRef> expected{{target.value(), SubElement::Whole}, {source.value(), SubElement::Whole}};
            EXPECT_TRUE(std::ranges::is_permutation(definition.refs, expected));
        }
    }
}

TEST(SnapConstraints, LineEndpointToArcCenterStillCreatesCoincident) {
    core::Document document;
    const auto style = app::ViewportStyle::makeDefault();
    app::DocumentView view{document, 0, style};
    auto& sketch = document.sketch();
    const auto arc = sketch.addArc({0, 0}, {2, 0}, {0, 2});
    const auto line = sketch.addLine({0, 0}, {-4, -4});
    ASSERT_TRUE(arc);
    ASSERT_TRUE(line);
    snap::SnapResult result;
    result.empty = false;
    result.pointSnap = {snap::PointSnapTypes::Center, {arc.value(), SubElement::Center}};
    ASSERT_TRUE(view.editorSession_.snapTool()->applySnapConstraint(result, {line.value(), SubElement::Start}));
    const auto constraints = sketch.constraints();
    ASSERT_TRUE(constraints);
    ASSERT_EQ(constraints.value().size(), 1U);
    EXPECT_EQ(constraints.value().front().definition.type, ConstraintType::Coincident);
}
}  // namespace
