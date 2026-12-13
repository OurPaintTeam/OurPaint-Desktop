#include <gtest/gtest.h>

#include <vector>

#include "Camera2D.h"
#include "ConstraintTool.h"
#include "Cpu2dPicker.h"
#include "Document.h"
#include "OverlayModel.h"
#include "SnapSystem.h"

namespace {
using namespace core::sketch;

class ConstraintToolBehavior : public testing::Test {
protected:
    core::Document document_;
    Sketch& sketch_ = document_.sketch();
    render::Camera2D camera_;
    snap::SnapSystem snap_{sketch_, camera_};
    OverlayModel overlay_{};
    Cpu2dPicker picker_{sketch_, camera_};
    ConstraintTool tool_{document_, overlay_, picker_};
};

TEST_F(ConstraintToolBehavior, AlignsTwoPointsWithoutTreatingThemAsTwoLines) {
    const auto a = sketch_.addPoint({0, 0});
    const auto b = sketch_.addLine({3, 1}, {5, 2});
    ASSERT_TRUE(a);
    ASSERT_TRUE(b);
    const GeometryRef first{a.value()}, second{b.value(), SubElement::Start};
    overlay_.selection_.model.replace(std::vector<GeometryRef>{first, second});
    tool_.setSubToolType(ToolId::Horizontal);
    ASSERT_EQ(sketch_.constraintCount(), 1u);
    EXPECT_NEAR(sketch_.pointPosition(first).value().y, sketch_.pointPosition(second).value().y, 1e-5);
}

TEST_F(ConstraintToolBehavior, DistanceConstrainsTheSelectedArcRadius) {
    const auto arc = sketch_.addArc({0, 0}, {3, 0}, {0, 3});
    ASSERT_TRUE(arc);
    overlay_.selection_.model.replace(GeometryRef{arc.value()});
    tool_.setValue(4);
    tool_.setSubToolType(ToolId::Distance);
    const auto constraints = sketch_.constraints();
    ASSERT_TRUE(constraints);
    ASSERT_EQ(constraints.value().size(), 1u);
    EXPECT_EQ(constraints.value()[0].definition.type, ConstraintType::Radius);
    const auto result = sketch_.entity(arc.value());
    ASSERT_TRUE(result);
    const auto& value = std::get<Arc2>(result.value().geometry);
    EXPECT_NEAR(std::hypot(value.start.x - value.center.x, value.start.y - value.center.y), 4, 1e-5);
}

TEST_F(ConstraintToolBehavior, FixCreatesOneRemovableConstraintForTheWholeNurbs) {
    const auto curve = sketch_.addEntity(NurbsCurve2{3, {{{0, 0}}, {{1, 1}}, {{2, 1}}, {{3, 0}}}, {1, 1, 1, 1}, {0, 0, 0, 0, 1, 1, 1, 1}});
    ASSERT_TRUE(curve);
    overlay_.selection_.model.replace(GeometryRef{curve.value()});
    tool_.setSubToolType(ToolId::Fix);
    const auto constraints = sketch_.constraints();
    ASSERT_TRUE(constraints);
    ASSERT_EQ(constraints.value().size(), 1u);
    EXPECT_EQ(constraints.value().front().definition.type, ConstraintType::Fix);
    EXPECT_EQ(constraints.value().front().definition.refs.front(), (GeometryRef{curve.value()}));
    ASSERT_TRUE(sketch_.removeConstraint(constraints.value().front().id));
    EXPECT_EQ(sketch_.constraintCount(), 0u);
}

TEST_F(ConstraintToolBehavior, G2AllowsOnlyOppositeEndsForClosure) {
    const auto curve = sketch_.addEntity(NurbsCurve2{3, {{{0, 0}}, {{1, 0}}, {{4, 1}}, {{5, 0}}}, {1, 1, 1, 1}, {0, 0, 0, 0, 1, 1, 1, 1}});
    ASSERT_TRUE(curve);
    const auto start = camera_.worldToScreenLogical({0, 0});
    const auto end = camera_.worldToScreenLogical({5, 0});
    const auto first = picker_.pickNurbsEndAtScreenLogical(start.x, start.y);
    const auto last = picker_.pickNurbsEndAtScreenLogical(end.x, end.y);
    ASSERT_TRUE(first);
    ASSERT_TRUE(last);
    EXPECT_EQ(first->ref.sub, SubElement::Start);
    EXPECT_EQ(last->ref.sub, SubElement::End);
    EXPECT_TRUE(sketch_.validateConstraint({ConstraintType::CurveG2, {first->ref, last->ref}}));
    EXPECT_FALSE(sketch_.validateConstraint({ConstraintType::CurveG2, {first->ref, first->ref}}));
}

TEST_F(ConstraintToolBehavior, G2PicksTwoCurvesThroughOverlappingGeometryAndRemembersTheirEnds) {
    ASSERT_TRUE(sketch_.addLine({0, 0}, {6, 0}));
    const auto a = sketch_.addEntity(NurbsCurve2{3, {{{0, 0}}, {{1, 0}}, {{2, 0}}, {{3, 0}}}, {1, 1, 1, 1}, {0, 0, 0, 0, 1, 1, 1, 1}});
    const auto b = sketch_.addEntity(NurbsCurve2{3, {{{6, 0}}, {{5, 0}}, {{4, 0}}, {{3, 0}}}, {1, 1, 1, 1}, {0, 0, 0, 0, 1, 1, 1, 1}});
    ASSERT_TRUE(a);
    ASSERT_TRUE(b);
    sketch_.pushState();
    tool_.setSubToolType(ToolId::Curvature);
    const auto click = [&](double x) {
        const auto p = camera_.worldToScreenLogical({x, 0});
        tool_.onMouseButton({p.x, p.y, input::MouseButton::Left});
    };
    click(2.5);
    click(2.5);
    EXPECT_EQ(sketch_.constraintCount(), 0u);
    click(3.5);
    const auto constraints = sketch_.constraints();
    ASSERT_TRUE(constraints);
    ASSERT_EQ(constraints.value().size(), 1u);
    const auto& definition = constraints.value().front().definition;
    EXPECT_EQ(definition.type, ConstraintType::CurveG2);
    EXPECT_EQ(definition.refs, (std::vector<GeometryRef>{{a.value(), SubElement::End}, {b.value(), SubElement::End}}));
    sketch_.undo();
    EXPECT_EQ(sketch_.constraintCount(), 0u);
    sketch_.redo();
    EXPECT_EQ(sketch_.constraintCount(), 1u);
}

TEST_F(ConstraintToolBehavior, AppliesHorizontalToBothSelectedLinesInOneUndoStep) {
    const auto first = sketch_.addLine({0, 0}, {4, 0});
    const auto second = sketch_.addLine({0, 3}, {5, 3});
    ASSERT_TRUE(first);
    ASSERT_TRUE(second);
    sketch_.pushState();

    const GeometryRef firstRef{first.value()};
    const GeometryRef secondRef{second.value()};
    overlay_.selection_.model.replace(std::vector<GeometryRef>{firstRef, secondRef});
    tool_.setValue(8.0);
    tool_.setSubToolType(ToolId::Horizontal);

    const auto constraints = sketch_.constraints();
    ASSERT_TRUE(constraints);
    ASSERT_EQ(constraints.value().size(), 2U);
    EXPECT_EQ(constraints.value()[0].definition.type, ConstraintType::Horizontal);
    EXPECT_EQ(constraints.value()[1].definition.type, ConstraintType::Horizontal);
    EXPECT_EQ(constraints.value()[0].definition.refs, std::vector<GeometryRef>{firstRef});
    EXPECT_EQ(constraints.value()[1].definition.refs, std::vector<GeometryRef>{secondRef});

    sketch_.undo();
    EXPECT_EQ(sketch_.entityCount(), 2U);
    EXPECT_EQ(sketch_.constraintCount(), 0U);
    sketch_.redo();
    EXPECT_EQ(sketch_.constraintCount(), 2U);
}

TEST_F(ConstraintToolBehavior, RollsBackFixBatchWithAStaleSelectionWithoutRecordingUndo) {
    const auto point = sketch_.addPoint({2, 3});
    ASSERT_TRUE(point);
    sketch_.pushState();

    const GeometryRef pointRef{point.value()};
    overlay_.selection_.model.replace(std::vector<GeometryRef>{pointRef, {EntityId(9999)}});
    tool_.setSubToolType(ToolId::Fix);

    EXPECT_EQ(sketch_.constraintCount(), 0U);
    const auto position = sketch_.pointPosition(pointRef);
    ASSERT_TRUE(position);
    EXPECT_EQ(position.value(), (Vec2{2, 3}));

    sketch_.undo();
    EXPECT_EQ(sketch_.entityCount(), 0U);
}
}  // namespace
