#include <gtest/gtest.h>

#include <algorithm>
#include <vector>

#include "Cpu3dPicker.h"
#include "CursorTool.h"
#include "SketchPrimitives.h"
#include "RectSelectionMode.h"
#include "SnapTool.h"
#include "SnapSystem.h"
#include "render/constraints/ConstraintLayout.h"

namespace {
using namespace core::sketch;
using app::RectSelectionMode;

bool contains(const std::vector<GeometryRef>& picked, GeometryRef ref) {
    return std::find(picked.begin(), picked.end(), ref) != picked.end();
}

class MarqueeSelection : public testing::Test {
protected:
    core::Document document_;
    Sketch& sketch_ = document_.sketch();
    render::Camera camera_;
    app::SketchPrimitives primitives_{sketch_, camera_};
    Cpu3dPicker picker_{primitives_};
    app::SketchProjection projection_{camera_};

    void SetUp() override {
        camera_.setViewport(800, 600, 2.0);
        camera_.setStandardView(render::StandardView::Top);
        camera_.zoom(0.01f / camera_.worldUnitsPerPixel());
    }

    std::vector<GeometryRef> pickInSketchRect(double x1, double y1, double x2, double y2, RectSelectionMode mode) const {
        const auto a = projection_.sketchToScreen({x1, y1}).value();
        const auto b = projection_.sketchToScreen({x2, y2}).value();
        return picker_.pickInRectAtScreenLogical(a.x, a.y, b.x, b.y, mode);
    }
};

TEST_F(MarqueeSelection, CrossingIncludesTangentCircleAndWindowRequiresItsFullExtent) {
    const auto circle = sketch_.addCircle({0, 0}, 5);
    ASSERT_TRUE(circle);
    const GeometryRef whole{circle.value()};
    const auto tangent = pickInSketchRect(5, -1, 6, 1, RectSelectionMode::Crossing);
    EXPECT_TRUE(contains(tangent, whole));
    const auto insideCircle = pickInSketchRect(-1, -1, 1, 1, RectSelectionMode::Crossing);
    EXPECT_FALSE(contains(insideCircle, whole));
    EXPECT_TRUE(contains(insideCircle, {circle.value(), SubElement::Center}));
    EXPECT_FALSE(contains(pickInSketchRect(-5, -5, 4, 5, RectSelectionMode::Window), whole));
    EXPECT_TRUE(contains(pickInSketchRect(5, 5, -5, -5, RectSelectionMode::Window), whole));
}

TEST_F(MarqueeSelection, WindowIncludesArcOnlyIfItsSweepFitsEvenWhenCenterIsOutside) {
    const auto arc = sketch_.addArc({0, 0}, {3, -4}, {3, 4});
    ASSERT_TRUE(arc);
    const GeometryRef whole{arc.value()};
    // Both endpoints have X = 3. The arc crosses the positive X axis at (5, 0).
    const auto clipped = pickInSketchRect(2.5, -4.5, 4.5, 4.5, RectSelectionMode::Window);
    EXPECT_FALSE(contains(clipped, whole));
    EXPECT_TRUE(contains(clipped, {arc.value(), SubElement::Start}));
    EXPECT_TRUE(contains(clipped, {arc.value(), SubElement::End}));
    EXPECT_TRUE(contains(pickInSketchRect(2.5, -4.5, 4.5, 4.5, RectSelectionMode::Crossing), whole));
    EXPECT_TRUE(contains(pickInSketchRect(2.5, -4.5, 5.5, 4.5, RectSelectionMode::Window), whole));
}

TEST_F(MarqueeSelection, ReversingDragChangesPreviewAndReleaseUsesFinalDirection) {
    const auto longLine = sketch_.addLine({-4, 0}, {0.8, 0});
    const auto shortLine = sketch_.addLine({0.4, 0.5}, {1, 0.5});
    const auto point = sketch_.addPoint({0, -2});
    ASSERT_TRUE(longLine);
    ASSERT_TRUE(shortLine);
    ASSERT_TRUE(point);

    app::ConstraintLayout layout;
    app::ConstraintPresentationState presentation;
    OverlayModel overlay{};
    const snap::SnapSystem snapSystem{sketch_, projection_, picker_};
    SnapTool snapTool{document_, overlay, picker_, layout, snapSystem};
    app::CursorTool tool{
        document_, projection_, snapTool, picker_, overlay, presentation, layout
    };
    auto& selection = overlay.selection_.model;
    const GeometryRef prior{point.value()};
    const GeometryRef longWhole{longLine.value()};
    const GeometryRef longEnd{longLine.value(), SubElement::End};
    const GeometryRef shortWhole{shortLine.value()};
    selection.replace(prior);

    using input::MouseButton;
    using input::MouseButtonAction;
    const auto shift = input::Modifiers::Shift;
    tool.onMouseButton({400, 200, MouseButton::Left, MouseButtonAction::Press, MouseButton::Left, shift});
    tool.onMouseMove({600, 400, MouseButton::Left, shift});
    ASSERT_TRUE(overlay.selectionRect_);
    EXPECT_EQ(overlay.selectionRect_->mode, RectSelectionMode::Window);
    EXPECT_TRUE(selection.contains(shortWhole));
    EXPECT_FALSE(selection.contains(longWhole));
    EXPECT_TRUE(selection.contains(longEnd));
    EXPECT_TRUE(selection.contains(prior));

    tool.onMouseMove({200, 400, MouseButton::Left, shift});
    ASSERT_TRUE(overlay.selectionRect_);
    EXPECT_EQ(overlay.selectionRect_->mode, RectSelectionMode::Crossing);
    EXPECT_FALSE(selection.contains(shortWhole));
    EXPECT_TRUE(selection.contains(longWhole));
    EXPECT_FALSE(selection.contains(longEnd));
    EXPECT_TRUE(selection.contains(prior));

    tool.onMouseButton({600, 400, MouseButton::Left, MouseButtonAction::Release, MouseButton::None, shift});
    EXPECT_FALSE(overlay.selectionRect_);
    EXPECT_TRUE(selection.contains(shortWhole));
    EXPECT_FALSE(selection.contains(longWhole));
    EXPECT_TRUE(selection.contains(longEnd));
    EXPECT_TRUE(selection.contains(prior));
}

TEST_F(MarqueeSelection, DragSnapJoinsOnePointWithoutMovingTheDestinationAndUndoesTogether) {
    const Vec2 original{-2, 1};
    const Vec2 destination{1, 0};
    const auto source = sketch_.addPoint(original);
    const auto target = sketch_.addLine(destination, {2, 0});
    ASSERT_TRUE(source);
    ASSERT_TRUE(target);
    sketch_.pushState();

    app::ConstraintLayout layout;
    app::ConstraintPresentationState presentation;
    OverlayModel overlay{};
    const snap::SnapSystem snapSystem{sketch_, projection_, picker_};
    SnapTool snapTool{document_, overlay, picker_, layout, snapSystem};
    app::CursorTool tool{document_, projection_, snapTool, picker_, overlay, presentation, layout};

    const auto mouseDown = projection_.sketchToScreen({original.x, original.y});
    const auto endpoint = projection_.sketchToScreen({destination.x, destination.y});
    ASSERT_TRUE(mouseDown);
    ASSERT_TRUE(endpoint);
    using input::MouseButton;
    using input::MouseButtonAction;
    tool.onMouseButton({mouseDown->x, mouseDown->y, MouseButton::Left, MouseButtonAction::Press, MouseButton::Left});
    tool.onMouseMove({endpoint->x, endpoint->y - 8.0, MouseButton::Left});
    ASSERT_TRUE(overlay.snapFeedback());
    EXPECT_EQ(overlay.snapFeedback()->glyph, app::SnapGlyph::Endpoint);
    const GeometryRef moving{source.value(), SubElement::Whole};
    const GeometryRef anchor{target.value(), SubElement::Start};
    const auto snapped = sketch_.pointPosition(moving);
    ASSERT_TRUE(snapped);
    EXPECT_NEAR(snapped.value().x, destination.x, 1e-6);
    EXPECT_NEAR(snapped.value().y, destination.y, 1e-6);
    EXPECT_EQ(sketch_.constraintCount(), 0U);

    tool.onMouseMove({endpoint->x, endpoint->y - 20.0, MouseButton::Left});
    EXPECT_FALSE(overlay.snapFeedback());
    const auto free = sketch_.pointPosition(moving);
    const auto raw = projection_.screenToSketch({endpoint->x, endpoint->y - 20.0});
    ASSERT_TRUE(free);
    ASSERT_TRUE(raw);
    EXPECT_NEAR(free.value().x, raw->x, 1e-6);
    EXPECT_NEAR(free.value().y, raw->y, 1e-6);
    EXPECT_EQ(sketch_.constraintCount(), 0U);

    // Re-enter the capture area at release, without sending an intervening mouse move.
    tool.onMouseButton({endpoint->x, endpoint->y - 8.0, MouseButton::Left, MouseButtonAction::Release, MouseButton::None});
    EXPECT_FALSE(overlay.snapFeedback());
    const auto constraints = sketch_.constraints();
    ASSERT_TRUE(constraints);
    ASSERT_EQ(constraints.value().size(), 1U);
    EXPECT_EQ(constraints.value().front().definition.type, ConstraintType::Coincident);
    EXPECT_EQ(constraints.value().front().definition.refs, (std::vector<GeometryRef>{moving, anchor}));
    const auto moved = sketch_.pointPosition(moving);
    const auto anchored = sketch_.pointPosition(anchor);
    ASSERT_TRUE(moved);
    ASSERT_TRUE(anchored);
    EXPECT_NEAR(moved.value().x, destination.x, 1e-6);
    EXPECT_NEAR(moved.value().y, destination.y, 1e-6);
    EXPECT_NEAR(anchored.value().x, destination.x, 1e-6);
    EXPECT_NEAR(anchored.value().y, destination.y, 1e-6);

    sketch_.undo();
    EXPECT_EQ(sketch_.constraintCount(), 0U);
    const auto restored = sketch_.pointPosition(moving);
    ASSERT_TRUE(restored);
    EXPECT_NEAR(restored.value().x, original.x, 1e-6);
    EXPECT_NEAR(restored.value().y, original.y, 1e-6);
}
}  // namespace
