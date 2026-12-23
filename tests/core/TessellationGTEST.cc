#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <vector>

#include "Tessellation.h"

namespace tessellation {
namespace {

using namespace core::sketch;

void expectConnected(const Polyline& lines, Vec2 start, Vec2 end) {
    ASSERT_FALSE(lines.empty());
    Vec2 previous = start;
    for (const auto& line : lines) {
        EXPECT_EQ(line.start, previous);
        EXPECT_NE(line.start, line.end);
        EXPECT_TRUE(std::isfinite(line.end.x) && std::isfinite(line.end.y));
        previous = line.end;
    }
    EXPECT_EQ(previous, end);
}

void expectCircularChords(const Polyline& lines, Circle2 circle, double sweep, double tolerance) {
    double angle = 0.0;
    for (const auto& [start, end] : lines) {
        const Vec2 a{start.x - circle.center.x, start.y - circle.center.y};
        const Vec2 b{end.x - circle.center.x, end.y - circle.center.y};
        EXPECT_NEAR(std::hypot(a.x, a.y), circle.radius, 1e-12);
        EXPECT_NEAR(std::hypot(b.x, b.y), circle.radius, 1e-12);
        EXPECT_LE(circle.radius - 0.5 * std::hypot(a.x + b.x, a.y + b.y), tolerance);
        const double step = std::atan2(a.x * b.y - a.y * b.x, a.x * b.x + a.y * b.y);
        EXPECT_GT(step, 0.0);
        angle += step;
    }
    EXPECT_NEAR(angle, sweep, 1e-12);
}

TEST(Tessellation, CircleClosesExactlyAndRefinesWithTolerance) {
    const Circle2 circle{{-3, 5}, 4};
    const auto lines = tessellateCircle(circle, 0.01);
    expectConnected(lines, {1, 5}, {1, 5});
    expectCircularChords(lines, circle, 2 * std::numbers::pi, 0.01);
    const auto coarse = tessellateCircle(circle, 10.0);
    EXPECT_GE(coarse.size(), 3u);
    EXPECT_LT(coarse.size(), lines.size());
}

TEST(Tessellation, ArcCrossesAtanBranchCutAndPreservesMajorSweeps) {
    const Arc2 crossing{{0, 0}, {-1, 1}, {-1, -1}};
    const auto shortArc = tessellateArc(crossing, 0.01);
    expectConnected(shortArc, crossing.start, crossing.end);
    expectCircularChords(shortArc, {crossing.center, std::numbers::sqrt2}, std::numbers::pi / 2, 0.01);

    const Arc2 major{{2, 3}, {2, 4}, {3, 3}};
    const auto longArc = tessellateArc(major, 0.01);
    expectConnected(longArc, major.start, major.end);
    expectCircularChords(longArc, {major.center, 1}, 1.5 * std::numbers::pi, 0.01);
}

TEST(Tessellation, UnsolvedArcUsesStartRadiusAndEndDirection) {
    const auto lines = tessellateArc({{1, 1}, {3, 1}, {1, 6}}, 0.05);
    expectConnected(lines, {3, 1}, {1, 3});
    expectCircularChords(lines, {{1, 1}, 2}, std::numbers::pi / 2, 0.05);
}

TEST(Tessellation, RationalQuadraticRepresentsQuarterCircleOnShiftedDomain) {
    const NurbsCurve2 curve{2, {{{1, 0}}, {{1, 1}}, {{0, 1}}}, {1, std::sqrt(0.5), 1}, {2, 2, 2, 7, 7, 7}};
    const auto lines = tessellateNurbs(curve, 0.001);
    expectConnected(lines, {1, 0}, {0, 1});
    expectCircularChords(lines, {{0, 0}, 1}, std::numbers::pi / 2, 0.001);
}

TEST(Tessellation, ShortSpanAndRepeatedKnotRetainCornerWithoutRedundantSamples) {
    const NurbsCurve2 curve{2, {{{0, 0}}, {{1, 0}}, {{2, 0}}, {{2, 1}}, {{2, 2}}}, {1, 2, 1, 2, 1}, {0, 0, 0, 1e-10, 1e-10, 1, 1, 1}};
    const auto lines = tessellateNurbs(curve, 0.01);
    ASSERT_EQ(lines.size(), 2u);
    expectConnected(lines, {0, 0}, {2, 2});
    EXPECT_EQ(lines.front().end, (Vec2{2, 0}));
}

TEST(Tessellation, NonuniformSpansShareTheWeightedPointAtTheInteriorKnot) {
    const NurbsCurve2 curve{2, {{{0, 0}}, {{1, 3}}, {{4, 3}}, {{5, 0}}}, {1, 1, 3, 1}, {0, 0, 0, 1, 4, 4, 4}};
    const auto lines = tessellateNurbs(curve, 0.01);
    expectConnected(lines, {0, 0}, {5, 0});
    // At u = 1 the two nonzero basis values are 3/4 and 1/4. The weights equalize their contributions.
    EXPECT_TRUE(std::ranges::any_of(lines, [](Line2 line) { return line.end == Vec2{2.5, 3}; }));
}

TEST(Tessellation, UnclampedCubicEvaluatesTheActiveDomainAndItsInteriorKnot) {
    const NurbsCurve2 curve{3, {{{0, 0}}, {{1, 3}}, {{2, 0}}, {{3, -3}}, {{4, 0}}}, {1, 1, 1, 1, 1}, {0, 1, 2, 3, 4, 5, 6, 7, 8}};
    const auto lines = tessellateNurbs(curve, 0.001);
    ASSERT_FALSE(lines.empty());
    EXPECT_NEAR(lines.front().start.x, 1.0, 1e-12);
    EXPECT_NEAR(lines.front().start.y, 2.0, 1e-12);
    EXPECT_NEAR(lines.back().end.x, 3.0, 1e-12);
    EXPECT_NEAR(lines.back().end.y, -2.0, 1e-12);
    EXPECT_TRUE(std::ranges::any_of(lines, [](Line2 line) { return std::hypot(line.end.x - 2, line.end.y) < 1e-12; }));
}

TEST(Tessellation, InflectionAtChordMidpointDoesNotHideEitherLobe) {
    const NurbsCurve2 curve{3, {{{0, 0}}, {{1, 3}}, {{2, -3}}, {{3, 0}}}, {1, 1, 1, 1}, {0, 0, 0, 0, 1, 1, 1, 1}};
    const auto lines = tessellateNurbs(curve, 0.01);
    expectConnected(lines, {0, 0}, {3, 0});
    EXPECT_TRUE(std::ranges::any_of(lines, [](Line2 line) { return line.end.y > 0.8; }));
    EXPECT_TRUE(std::ranges::any_of(lines, [](Line2 line) { return line.end.y < -0.8; }));
}

TEST(Tessellation, CoarseToleranceKeepsClosedCurvesButSkipsConstantSpans) {
    const NurbsCurve2 loop{3, {{{0, 0}}, {{1, 2}}, {{-1, 2}}, {{0, 0}}}, {1, 1, 1, 1}, {0, 0, 0, 0, 1, 1, 1, 1}};
    const auto lines = tessellateNurbs(loop, 10.0);
    expectConnected(lines, {0, 0}, {0, 0});
    EXPECT_GE(lines.size(), 2u);

    const NurbsCurve2 constant{1, {{{1, 1}}, {{1, 1}}}, {1, 1}, {0, 0, 1, 1}};
    EXPECT_TRUE(tessellateNurbs(constant, 0.1).empty());
}

TEST(Tessellation, RejectsInvalidGeometryAndTolerance) {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const NurbsCurve2 line{1, {{{0, 0}}, {{1, 1}}}, {1, 1}, {0, 0, 1, 1}};
    for (double tolerance : {0.0, -1.0, nan, std::numeric_limits<double>::infinity()}) {
        EXPECT_TRUE(tessellateCircle({{0, 0}, 1}, tolerance).empty());
        EXPECT_TRUE(tessellateArc({{0, 0}, {1, 0}, {0, 1}}, tolerance).empty());
        EXPECT_TRUE(tessellateNurbs(line, tolerance).empty());
    }
    EXPECT_TRUE(tessellateCircle({{0, 0}, 0}, 0.1).empty());
    EXPECT_TRUE(tessellateCircle({{nan, 0}, 1}, 0.1).empty());
    EXPECT_TRUE(tessellateArc({{0, 0}, {1, 0}, {1, 0}}, 0.1).empty());
    EXPECT_TRUE(tessellateArc({{0, 0}, {1, 0}, {0, 0}}, 0.1).empty());

    auto invalid = line;
    invalid.degree = 2;
    EXPECT_TRUE(tessellateNurbs(invalid, 0.1).empty());
    invalid = line;
    invalid.controlPoints[1].position.x = nan;
    EXPECT_TRUE(tessellateNurbs(invalid, 0.1).empty());
    for (const auto& weights : std::vector<std::vector<double>>{{1}, {1, 0}, {-1, 1}, {nan, 1}}) {
        invalid = line;
        invalid.weights = weights;
        EXPECT_TRUE(tessellateNurbs(invalid, 0.1).empty());
    }
    for (const auto& knots : std::vector<std::vector<double>>{{0, 1}, {0, 0, 0, 0}, {0, 2, 1, 3}, {0, nan, 1, 1}}) {
        invalid = line;
        invalid.knots = knots;
        EXPECT_TRUE(tessellateNurbs(invalid, 0.1).empty());
    }
}

}  // namespace
}  // namespace tessellation
