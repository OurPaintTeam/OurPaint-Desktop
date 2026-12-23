#include "Tessellation.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>

#include "geometry/primitives/ArcAlgorithms.h"
#include "geometry/primitives/SegmentAlgorithms.h"

namespace tessellation {
namespace {

using namespace core::sketch;
using std::size_t;

constexpr size_t kMaxSegments = 65536;
constexpr double kFullTurn = 2.0 * std::numbers::pi;

bool positiveFinite(double value) {
    return value > 0.0 && std::isfinite(value);
}

Polyline circularSegments(Vec2 center, double radius, Vec2 start, Vec2 end, double sweep, double maxDeviation) {
    // Sagitta = 2r sin^2(step / 4). Avoid subtracting a small tolerance from a large radius.
    const double ratio = std::min(maxDeviation / radius, 1.0);
    const double step = std::min(std::numbers::pi / 2.0, 4.0 * std::asin(std::sqrt(0.5 * ratio)));
    const double count = step > 0.0 ? std::ceil(sweep / step) : kMaxSegments;
    const auto segments = static_cast<size_t>(std::min(count, static_cast<double>(kMaxSegments)));
    const double startAngle = std::atan2(start.y - center.y, start.x - center.x);

    Polyline lines;
    lines.reserve(segments);
    Vec2 previous = start;
    for (size_t i = 1; i <= segments; ++i) {
        Vec2 next = end;
        if (i < segments) {
            const double angle = startAngle + sweep * static_cast<double>(i) / static_cast<double>(segments);
            next = {center.x + radius * std::cos(angle), center.y + radius * std::sin(angle)};
        }
        if (!geometry::math::isFinite(next)) {
            return {};
        }
        if (previous != next) {
            lines.push_back({previous, next});
        }
        previous = next;
    }
    return lines;
}

size_t validatedSpanCount(const NurbsCurve2& curve) {
    const auto count = curve.controlPoints.size();
    const auto degree = static_cast<size_t>(curve.degree);
    const auto& knots = curve.knots;
    if (curve.degree < 1 || degree >= count || curve.weights.size() != count || knots.size() != count + degree + 1) {
        return 0;
    }
    for (size_t i = 0; i < count; ++i) {
        if (!geometry::math::isFinite(curve.controlPoints[i].position) || !positiveFinite(curve.weights[i])) {
            return 0;
        }
    }
    if (!std::isfinite(knots.back() - knots.front())) {
        return 0;
    }
    size_t spans = 0;
    size_t multiplicity = 0;
    for (size_t i = 0; i < knots.size(); ++i) {
        if (!std::isfinite(knots[i]) || (i > 0 && knots[i] < knots[i - 1])) {
            return 0;
        }
        multiplicity = i > 0 && knots[i] == knots[i - 1] ? multiplicity + 1 : 1;
        const bool endpoint = knots[i] == knots.front() || knots[i] == knots.back();
        if (multiplicity > degree + endpoint) {
            return 0;
        }
        if (i > degree && i <= count && knots[i] > knots[i - 1]) {
            ++spans;
        }
    }
    return spans;
}

struct Control {
    Vec2 point;
    double weight;
};

// Interpolate in homogeneous coordinates, keeping the Cartesian point for flatness checks.
Control blend(Control a, Control b, double t) {
    const double weight = std::lerp(a.weight, b.weight, t);
    const double fraction = a.weight == b.weight ? t : std::min(1.0, t * b.weight / weight);
    return {{std::lerp(a.point.x, b.point.x, fraction), std::lerp(a.point.y, b.point.y, fraction)}, weight};
}

// Insert both boundary knots locally to extract one rational Bezier segment.
// Only the degree + 1 controls influencing this span participate.
void extractSpan(const NurbsCurve2& curve, size_t span, std::span<Control> controls) {
    const size_t degree = controls.size() - 1;
    const size_t first = span - degree;
    const auto& knots = curve.knots;
    const double a = knots[span];
    const double b = knots[span + 1];
    for (size_t i = 0; i <= degree; ++i) {
        controls[i] = {curve.controlPoints[first + i].position, curve.weights[first + i]};
    }

    // Clamp the right boundary to b, then the left boundary to a.
    for (size_t level = 1; level < degree; ++level) {
        for (size_t i = degree; i > level; --i) {
            const double left = knots[first + i];
            const double right = knots[span + i + 1 - level];
            controls[i] = blend(controls[i - 1], controls[i], (b - left) / (right - left));
        }
    }
    for (size_t level = 1; level < degree; ++level) {
        for (size_t i = 0; i < degree - level; ++i) {
            const double left = knots[first + i + level];
            controls[i] = blend(controls[i], controls[i + 1], (a - left) / (b - left));
        }
    }
}

bool withinTolerance(std::span<const Control> controls, const Line2& chord, double maxDeviation) {
    // A nonconstant loop needs a split even if its entire extent is below the tolerance.
    if (chord.start == chord.end) {
        return std::ranges::all_of(controls, [&](const Control& control) { return control.point == chord.start; });
    }

    // With positive weights the curve lies in the convex hull of its controls.
    // Distance to the finite chord also catches collinear reversals.
    for (size_t i = 1; i + 1 < controls.size(); ++i) {
        const auto point = controls[i].point;
        const auto closest = geometry::primitives::closestPointOnSegment(point, chord);
        if (!closest || geometry::math::distance(point, *closest) > maxDeviation) {
            return false;
        }
    }
    return true;
}

void appendSpan(std::span<Control> controls, std::span<Control> scratch, double maxDeviation, Polyline& lines) {
    const Line2 chord{lines.empty() ? controls.front().point : lines.back().end, controls.back().point};
    if (scratch.empty() || withinTolerance(controls, chord, maxDeviation)) {
        if (chord.start != chord.end) {
            lines.push_back(chord);
        }
        return;
    }

    // Split at 1/2 by de Casteljau. Keep the left half in place and save the
    // right half until the left has been emitted, reusing storage at each depth.
    const size_t degree = controls.size() - 1;
    auto right = scratch.first(controls.size());
    scratch = scratch.subspan(controls.size());
    right[degree] = controls.back();
    for (size_t level = 1; level <= degree; ++level) {
        for (size_t i = degree; i >= level; --i) {
            controls[i] = blend(controls[i - 1], controls[i], 0.5);
        }
        right[degree - level] = controls.back();
    }
    appendSpan(controls, scratch, maxDeviation, lines);
    appendSpan(right, scratch, maxDeviation, lines);
}

}  // namespace

Polyline tessellateCircle(const Circle2& circle, double maxDeviation) {
    if (!geometry::math::isFinite(circle) || circle.radius <= 0.0 || !positiveFinite(maxDeviation)) {
        return {};
    }
    const Vec2 start{circle.center.x + circle.radius, circle.center.y};
    return circularSegments(circle.center, circle.radius, start, start, kFullTurn, maxDeviation);
}

Polyline tessellateArc(const Arc2& arc, double maxDeviation) {
    if (!geometry::math::isFinite(arc) || !positiveFinite(maxDeviation)) {
        return {};
    }
    const double radius = std::hypot(arc.start.x - arc.center.x, arc.start.y - arc.center.y);
    const Vec2 offset = geometry::math::subtract(arc.end, arc.center);
    const double endRadius = std::hypot(offset.x, offset.y);
    const double sweep = geometry::primitives::arcSweep(arc);
    if (!positiveFinite(radius) || !positiveFinite(endRadius) || sweep <= 0.0) {
        return {};
    }
    Vec2 end = arc.end;
    if (std::abs(radius - endRadius) > geometry::math::epsilon * radius) {
        end = {arc.center.x + radius * (offset.x / endRadius), arc.center.y + radius * (offset.y / endRadius)};
    }
    return circularSegments(arc.center, radius, arc.start, end, sweep, maxDeviation);
}

Polyline tessellateNurbs(const NurbsCurve2& curve, double maxDeviation) {
    const size_t spans = validatedSpanCount(curve);
    if (!spans || !positiveFinite(maxDeviation)) {
        return {};
    }

    // Divide the subdivision budget across spans, including very short knot intervals.
    const size_t levels = std::bit_width(std::max(size_t{1}, kMaxSegments / spans));
    const size_t degree = static_cast<size_t>(curve.degree);
    std::vector<Control> workspace((degree + 1) * levels);
    auto controls = std::span(workspace).first(degree + 1);
    auto scratch = std::span(workspace).subspan(degree + 1);
    Polyline lines;
    lines.reserve(spans);
    for (size_t span = degree; span < curve.controlPoints.size(); ++span) {
        if (curve.knots[span] < curve.knots[span + 1]) {
            extractSpan(curve, span, controls);
            appendSpan(controls, scratch, maxDeviation, lines);
        }
    }
    return lines;
}

}  // namespace tessellation
