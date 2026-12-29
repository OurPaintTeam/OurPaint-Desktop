#ifndef OURPAINT_EDITOR_SNAP_ALGORITHMS_NURBS_GEOMETRY_H_
#define OURPAINT_EDITOR_SNAP_ALGORITHMS_NURBS_GEOMETRY_H_

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

#include "SketchTypes.h"
#include "tinynurbs/include/tinynurbs/core/evaluate.h"

namespace snap::util::nurbs {
using Curve = tinynurbs::RationalCurve3d;


inline std::optional<Curve> makeCurve(const core::sketch::NurbsCurve2& source) {
    const std::size_t count = source.controlPoints.size();
    if (source.degree < 1 || count <= static_cast<std::size_t>(source.degree) ||
        source.weights.size() != count || source.knots.size() != count + source.degree + 1 ||
        !std::is_sorted(source.knots.begin(), source.knots.end()) ||
        !std::all_of(source.knots.begin(), source.knots.end(), [](double knot) { return std::isfinite(knot); })) {
        return std::nullopt;
    }

    const double first = source.knots[static_cast<std::size_t>(source.degree)];
    const double last = source.knots[count];
    if (!std::isfinite(first) || !std::isfinite(last) || !(first < last)) {
        return std::nullopt;
    }

    Curve curve;
    curve.degree = static_cast<unsigned>(source.degree);
    curve.knots = source.knots;
    curve.control_points.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const auto& point = source.controlPoints[i].position;
        const double weight = source.weights[i];
        if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(weight)) {
            return std::nullopt;
        }
        curve.control_points.emplace_back(point.x, point.y, 0.0);
        curve.weights.push_back(weight);
    }
    return curve;
}


inline std::optional<core::sketch::Vec2> pointAt(const Curve& curve, double parameter) {
    if (!std::isfinite(parameter)) {
        return std::nullopt;
    }
    const auto point = tinynurbs::curvePoint(curve, parameter);
    if (!std::isfinite(point.x) || !std::isfinite(point.y)) {
        return std::nullopt;
    }
    return core::sketch::Vec2{point.x, point.y};
}


inline std::optional<core::sketch::Vec2> tangentAt(const Curve& curve, double parameter) {
    if (!std::isfinite(parameter)) {
        return std::nullopt;
    }
    const auto tangent = tinynurbs::curveTangent(curve, parameter);
    if (!std::isfinite(tangent.x) || !std::isfinite(tangent.y) ||
        (tangent.x * tangent.x + tangent.y * tangent.y) <= 1e-24) {
        return std::nullopt;
    }
    return core::sketch::Vec2{tangent.x, tangent.y};
}


inline std::optional<core::sketch::Vec2> derivativeAt(const Curve& curve, double parameter) {
    if (!std::isfinite(parameter)) {
        return std::nullopt;
    }
    const auto derivatives = tinynurbs::curveDerivatives(curve, 1, parameter);
    if (derivatives.size() < 2 || !std::isfinite(derivatives[1].x) ||
        !std::isfinite(derivatives[1].y) ||
        (derivatives[1].x * derivatives[1].x + derivatives[1].y * derivatives[1].y) <= 1e-24) {
        return std::nullopt;
    }
    return core::sketch::Vec2{derivatives[1].x, derivatives[1].y};
}


inline double firstParameter(const Curve& curve) {
    return curve.knots[curve.degree];
}


inline double lastParameter(const Curve& curve) {
    return curve.knots[curve.control_points.size()];
}


inline double squaredDistance(core::sketch::Vec2 a, core::sketch::Vec2 b) {
    const double dx = a.x - b.x;
    const double dy = a.y - b.y;
    return dx * dx + dy * dy;
}


struct ClosestPoint {
    double parameter = 0.0;
    core::sketch::Vec2 point;
};


inline std::optional<ClosestPoint> closestPointAndParameter(
    core::sketch::Vec2 query, const core::sketch::NurbsCurve2& source) {
    const auto curve = makeCurve(source);
    if (!curve || !std::isfinite(query.x) || !std::isfinite(query.y)) {
        return std::nullopt;
    }

    const std::size_t count = source.controlPoints.size();
    const std::size_t degree = static_cast<std::size_t>(source.degree);
    constexpr std::size_t samplesPerSpan = 64;
    double bestDistance = std::numeric_limits<double>::infinity();
    std::optional<ClosestPoint> bestPoint;

    auto consider = [&](double parameter) {
        const auto point = pointAt(*curve, parameter);
        if (!point) {
            return;
        }
        const double distance = squaredDistance(*point, query);
        if (distance < bestDistance) {
            bestDistance = distance;
            bestPoint = ClosestPoint{parameter, *point};
        }
    };

    auto refineMinimum = [&](double spanStart, double spanEnd, double left, double right) {
        constexpr double ratio = 0.6180339887498948482;
        double x1 = right - ratio * (right - left);
        double x2 = left + ratio * (right - left);
        auto objective = [&](double parameter) {
            const auto point = pointAt(*curve, parameter);
            return point ? squaredDistance(*point, query) : std::numeric_limits<double>::infinity();
        };
        double f1 = objective(x1);
        double f2 = objective(x2);
        for (int iteration = 0; iteration < 48; ++iteration) {
            if (f1 <= f2) {
                right = x2;
                x2 = x1;
                f2 = f1;
                x1 = right - ratio * (right - left);
                f1 = objective(x1);
            } else {
                left = x1;
                x1 = x2;
                f1 = f2;
                x2 = left + ratio * (right - left);
                f2 = objective(x2);
            }
        }
        consider(std::clamp((left + right) * 0.5, spanStart, spanEnd));
    };

    for (std::size_t span = degree; span < count; ++span) {
        const double spanStart = source.knots[span];
        const double spanEnd = source.knots[span + 1];
        if (!(spanStart < spanEnd)) {
            continue;
        }

        std::vector<double> distances(samplesPerSpan + 1, std::numeric_limits<double>::infinity());
        for (std::size_t sample = 0; sample <= samplesPerSpan; ++sample) {
            const double parameter = spanStart + (spanEnd - spanStart) *
                                     static_cast<double>(sample) / static_cast<double>(samplesPerSpan);
            const auto point = pointAt(*curve, parameter);
            if (!point) {
                return std::nullopt;
            }
            distances[sample] = squaredDistance(*point, query);
        }

        consider(spanStart);
        consider(spanEnd);
        for (std::size_t sample = 0; sample <= samplesPerSpan; ++sample) {
            if ((sample > 0 && distances[sample] > distances[sample - 1]) ||
                (sample < samplesPerSpan && distances[sample] > distances[sample + 1])) {
                continue;
            }
            const std::size_t leftSample = sample == 0 ? 0 : sample - 1;
            const std::size_t rightSample = std::min(samplesPerSpan, sample + 1);
            const double left = spanStart + (spanEnd - spanStart) *
                                static_cast<double>(leftSample) / static_cast<double>(samplesPerSpan);
            const double right = spanStart + (spanEnd - spanStart) *
                                 static_cast<double>(rightSample) / static_cast<double>(samplesPerSpan);
            if (left < right) {
                refineMinimum(spanStart, spanEnd, left, right);
            }
            consider(spanStart + (spanEnd - spanStart) *
                     static_cast<double>(sample) / static_cast<double>(samplesPerSpan));
        }
    }
    return bestPoint;
}


inline std::optional<core::sketch::Vec2> closestPoint(
    core::sketch::Vec2 query, const core::sketch::NurbsCurve2& source) {
    const auto closest = closestPointAndParameter(query, source);
    return closest ? std::optional<core::sketch::Vec2>{closest->point} : std::nullopt;
}


struct SampledPoint {
    double parameter = 0.0;
    core::sketch::Vec2 point;
};


inline std::vector<SampledPoint> adaptiveSamples(
    const core::sketch::NurbsCurve2& source, double flatnessTolerance, int maxDepth = 14) {
    std::vector<SampledPoint> result;
    const auto curve = makeCurve(source);
    if (!curve || !std::isfinite(flatnessTolerance) || flatnessTolerance <= 0.0) {
        return result;
    }

    const std::size_t count = source.controlPoints.size();
    const std::size_t degree = static_cast<std::size_t>(source.degree);
    const double first = firstParameter(*curve);
    const double last = lastParameter(*curve);

    auto appendSpan = [&](auto&& self, double u0, core::sketch::Vec2 p0,
                          double u1, core::sketch::Vec2 p1, int depth) -> void {
        const double um = (u0 + u1) * 0.5;
        const double uq1 = (3.0 * u0 + u1) * 0.25;
        const double uq3 = (u0 + 3.0 * u1) * 0.25;
        const auto midpoint = pointAt(*curve, um);
        const auto quarter1 = pointAt(*curve, uq1);
        const auto quarter3 = pointAt(*curve, uq3);
        if (!midpoint || !quarter1 || !quarter3) {
            return;
        }
        const core::sketch::Vec2 chordMid{(p0.x + p1.x) * 0.5, (p0.y + p1.y) * 0.5};
        const core::sketch::Vec2 chordQuarter1{p0.x * 0.75 + p1.x * 0.25, p0.y * 0.75 + p1.y * 0.25};
        const core::sketch::Vec2 chordQuarter3{p0.x * 0.25 + p1.x * 0.75, p0.y * 0.25 + p1.y * 0.75};
        const double deviation = std::max({
            std::sqrt(squaredDistance(*midpoint, chordMid)),
            std::sqrt(squaredDistance(*quarter1, chordQuarter1)),
            std::sqrt(squaredDistance(*quarter3, chordQuarter3))});
        if (depth < maxDepth && deviation > flatnessTolerance) {
            self(self, u0, p0, um, *midpoint, depth + 1);
            self(self, um, *midpoint, u1, p1, depth + 1);
            return;
        }
        if (result.empty() || result.back().parameter < u0) {
            result.push_back({u0, p0});
        } else if (std::abs(result.back().parameter - u0) <= 1e-14 &&
                   std::sqrt(squaredDistance(result.back().point, p0)) > flatnessTolerance) {
            // Preserve a positional discontinuity at a full-multiplicity knot.
            result.push_back({u0, p0});
        }
        result.push_back({u1, p1});
    };

    // Split at every non-zero knot span so the adaptive evaluator never
    // subdivides across a knot discontinuity.
    for (std::size_t i = degree; i < count; ++i) {
        const double u0 = std::max(first, source.knots[i]);
        const double u1 = std::min(last, source.knots[i + 1]);
        if (!(u0 < u1)) {
            continue;
        }
        const auto p0 = pointAt(*curve, u0);
        const auto p1 = pointAt(*curve, u1);
        if (!p0 || !p1) {
            return {};
        }
        appendSpan(appendSpan, u0, *p0, u1, *p1, 0);
    }
    return result;
}
} // namespace snap::util::nurbs

#endif  // OURPAINT_EDITOR_SNAP_ALGORITHMS_NURBS_GEOMETRY_H_