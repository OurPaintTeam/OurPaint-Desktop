#include "RenderSceneBuilder.h"

#include <algorithm>
#include <cmath>

#include "OverlayModel.h"
#include "SketchPrimitives.h"
#include "Tessellation.h"
#include "ViewportStyle.h"
#include "constraints/ConstraintLayout.h"
#include "snap/SnapFeedbackBuilder.h"

namespace {

using namespace core::sketch;
using render::CoordinateSpace;
using render::DepthMode;
using render::LayerId;
using render::StrokeStyle;

glm::vec3 position(Vec2 p) { return {static_cast<float>(p.x), static_cast<float>(p.y), 0.0f}; }

Arc2 arcFromAngles(Vec2 center, double radius, double start, double end) {
    const auto at = [&](double angle) { return Vec2{center.x + radius * std::cos(angle), center.y + radius * std::sin(angle)}; };
    return {center, at(start), at(end)};
}

void addPolyline(render::RenderScene& scene, LayerId layer, const tessellation::Polyline& lines, const StrokeStyle& style) {
    for (const auto& line : lines) {
        scene.addEdge(layer, {position(line.start), position(line.end), style});
    }
}

void addCurve(render::RenderScene& scene, LayerId layer, const app::SketchPrimitives& primitives, const app::SketchPrimitives::Curve& curve,
              const StrokeStyle& style) {
    float phase = 0.0f;
    for (const auto& segment : primitives.segments(curve)) {
        scene.addEdge(layer, {segment.start, segment.end, style, phase});
        if (style.pattern != render::StipplePattern::CONTINUOUS && style.periodPx > 0) {
            const auto a = primitives.camera().worldToScreen(segment.start);
            const auto b = primitives.camera().worldToScreen(segment.end);
            if (a && b) {
                phase = std::fmod(phase + glm::distance(a->screen, b->screen), style.periodPx);
            }
        }
    }
}

}  // namespace

RenderSceneBuilder::RenderSceneBuilder(app::SketchPrimitives& primitives, const OverlayModel& overlay, const app::ViewportStyle& style,
                                       render::RenderScene& scene, const app::ConstraintLayout& constraints)
    : primitives_(primitives),
      overlay_(overlay),
      style_(style),
      scene_(scene),
      constraints_(constraints),
      grid_(scene.createLayer({.order = 0, .depthMode = DepthMode::AlwaysOnTop})),
      geometry_(scene.createLayer({.order = 10})),
      highlights_(scene.createLayer({.order = 20, .depthMode = DepthMode::AlwaysOnTop})),
      points_(scene.createLayer({.order = 30, .depthMode = DepthMode::AlwaysOnTop})),
      preview_(scene.createLayer({.order = 40, .depthMode = DepthMode::AlwaysOnTop})),
      markers_(scene.createLayer({.order = 50, .depthMode = DepthMode::AlwaysOnTop, .space = CoordinateSpace::Screen})),
      screen_(scene.createLayer({.order = 60, .depthMode = DepthMode::AlwaysOnTop, .space = CoordinateSpace::Screen})) {
    buildGrid();
    buildAxes();
}

void RenderSceneBuilder::buildGrid() {
    // Draw first without writing depth. Use integer ticks so major lines replace
    // their minor counterparts exactly and both boundaries are included.
    constexpr int extent = 10;
    constexpr int subdivisions = 5;
    for (int tick = -extent * subdivisions; tick <= extent * subdivisions; ++tick) {
        const float coordinate = static_cast<float>(tick) / subdivisions;
        const bool major = tick % subdivisions == 0;
        const auto color = tick == 0 ? style_.gridAxisColor : (major ? style_.gridMajorColor : style_.gridMinorColor);
        const StrokeStyle stroke{color, major ? 0.5f : 0.35f, 0.6f};
        scene_.addEdge(grid_, {{-extent, coordinate, 0}, {extent, coordinate, 0}, stroke});
        scene_.addEdge(grid_, {{coordinate, -extent, 0}, {coordinate, extent, 0}, stroke});
    }
}

void RenderSceneBuilder::buildAxes() {
    const auto axes = scene_.createLayer({.order = 5});
    scene_.addEdge(axes, {{0, 0, 0}, {1, 0, 0}, {{1, 0, 0, 1}, 1.0f}});
    scene_.addEdge(axes, {{0, 0, 0}, {0, 1, 0}, {{0, 1, 0, 1}, 1.0f}});
    scene_.addEdge(axes, {{0, 0, 0}, {0, 0, 1}, {{0, 0.4f, 1, 1}, 1.0f}});
}

void RenderSceneBuilder::rebuild() {
    primitives_.update();
    scene_.clearLayer(highlights_);
    scene_.clearLayer(preview_);
    scene_.clearLayer(markers_);
    scene_.clearLayer(screen_);

    buildSketch();
    buildPreview();
    buildConstraints();
    if (const auto& snap = overlay_.snapFeedback()) {
        app::appendSnapFeedback(*snap, primitives_.camera(), style_.snapFeedback, scene_, screen_);
    }
    buildSelectionRectangle();
}

void RenderSceneBuilder::buildSketch() {
    const auto& marker = style_.baseMarker;
    const bool rebuildBase = revision_              != primitives_.revision()   ||
                             lineStyle_             != style_.baseLine          ||
                             circleStyle_           != style_.baseCircle        ||
                             constructionColor_     != style_.constructionColor ||
                             pointStyle_.color      != marker.color             ||
                             pointStyle_.radiusPx   != marker.radiusPx          ||
                             pointStyle_.featherPx  != marker.featherPx;
    if (rebuildBase) {
        scene_.clearLayer(geometry_);
        scene_.clearLayer(points_);
        revision_ = primitives_.revision();
        lineStyle_ = style_.baseLine;
        circleStyle_ = style_.baseCircle;
        pointStyle_ = marker;
        constructionColor_ = style_.constructionColor;
    }
    const auto& feedback = overlay_.snapFeedback();
    const auto selected = [&](GeometryRef ref) {
        return overlay_.selection_.model.contains(ref) || std::ranges::find(overlay_.constraintRefs_, ref) != overlay_.constraintRefs_.end();
    };
    const auto source = [&](GeometryRef ref) { return feedback && std::ranges::find(feedback->sources, ref) != feedback->sources.end(); };
    for (const auto& curve : primitives_.curves()) {
        const bool circular = curve.kind == EntityKind::Circle || curve.kind == EntityKind::Arc;
        if (rebuildBase) {
            auto stroke = circular ? circleStyle_ : lineStyle_;
            if (curve.construction) {
                stroke.color = constructionColor_;
                stroke.pattern = render::StipplePattern::DASH_DOT_DOT;
            }
            addCurve(scene_, geometry_, primitives_, curve, stroke);
        }
        if (selected(curve.ref)) {
            addCurve(scene_, highlights_, primitives_, curve, circular ? style_.selectedCircle : style_.selectedLine);
        }
        if (source(curve.ref)) {
            addCurve(scene_, highlights_, primitives_, curve, style_.snapFeedback.referenceCurve);
        }
    }
    for (const auto& point : primitives_.points()) {
        if (rebuildBase) {
            scene_.addPoint(points_, {point.position, pointStyle_});
        }
        if (source(point.ref)) {
            scene_.addPoint(preview_, {point.position, style_.snapFeedback.referencePoint});
        } else if (selected(point.ref)) {
            scene_.addPoint(preview_, {point.position, style_.selectedMarker});
        }
    }
}

void RenderSceneBuilder::buildPreview() {
    const auto styled = [&](auto style, OverlayModel::OverlayType type) {
        if (type == OverlayModel::OverlayType::ConstraintHoverToObject) {
            style.color = style_.constraintHoverColor;
        }
        return style;
    };
    for (const auto& point : overlay_.points_) {
        scene_.addPoint(preview_, {{point.x, point.y, 0}, styled(style_.overlayMarker, point.type)});
    }
    for (const auto& line : overlay_.lines_) {
        scene_.addEdge(preview_, {{line.x1, line.y1, 0}, {line.x2, line.y2, 0}, styled(style_.overlayLine, line.type)});
    }
    const double tolerance = primitives_.tolerance();
    for (const auto& circle : overlay_.circles_) {
        const auto lines = tessellation::tessellateCircle({{circle.cx, circle.cy}, circle.r}, tolerance);
        addPolyline(scene_, preview_, lines, styled(style_.overlayCircle, circle.type));
    }
    for (const auto& arc : overlay_.arcs_) {
        const auto geometry = arcFromAngles({arc.cx, arc.cy}, arc.r, arc.startAngle, arc.endAngle);
        addPolyline(scene_, preview_, tessellation::tessellateArc(geometry, tolerance), styled(style_.overlayCircle, arc.type));
    }
    for (const auto& nurbs : overlay_.nurbs_) {
        addPolyline(scene_, preview_, tessellation::tessellateNurbs(nurbs.curve, tolerance), styled(style_.overlayLine, nurbs.type));
    }
}

void RenderSceneBuilder::buildSelectionRectangle() {
    if (!overlay_.selectionRect_) {
        return;
    }
    const auto& rect = *overlay_.selectionRect_;
    const auto& style = rect.mode == app::RectSelectionMode::Window ? style_.windowSelectionRect : style_.crossingSelectionRect;
    const glm::vec3 a{rect.xMin, rect.yMin, 0}, b{rect.xMax, rect.yMin, 0}, c{rect.xMax, rect.yMax, 0}, d{rect.xMin, rect.yMax, 0};
    scene_.addEdge(screen_, {a, b, style.stroke});
    scene_.addEdge(screen_, {b, c, style.stroke});
    scene_.addEdge(screen_, {c, d, style.stroke});
    scene_.addEdge(screen_, {d, a, style.stroke});
}

void RenderSceneBuilder::buildConstraints() {
    constexpr double tolerancePx = 0.25;
    for (const auto& marker : constraints_.markers()) {
        auto stroke = style_.constraintMarker.stroke;
        auto point = style_.constraintMarker.point;
        const auto represents = [&](const auto& id) { return id && std::ranges::find(marker.constraints, *id) != marker.constraints.end(); };
        if (represents(overlay_.draggedDimension)) {
            stroke.color = point.color = style_.constraintMarker.draggedColor;
        } else if (std::ranges::any_of(marker.constraints, [&](auto id) { return overlay_.selection_.model.contains(id); })) {
            stroke.color = point.color = style_.selectedLine.color;
        } else if (represents(overlay_.hoveredDimension)) {
            stroke.color = point.color = style_.constraintMarker.hoveredColor;
        }
        for (const auto& segment : marker.strokes) {
            scene_.addEdge(markers_, {glm::vec3(segment.start, 0), glm::vec3(segment.end, 0), stroke});
        }
        for (const auto& dot : marker.dots) {
            point.radiusPx = static_cast<float>(2.0 * dot.radiusPx);
            scene_.addPoint(markers_, {glm::vec3(dot.center, 0), point});
        }
        for (const auto& circle : marker.circles) {
            addPolyline(scene_, markers_, tessellation::tessellateCircle({{circle.center.x, circle.center.y}, circle.radiusPx}, tolerancePx), stroke);
        }
        for (const auto& arc : marker.arcs) {
            // The layout measures angles CCW in a Y-up frame. Reverse the sweep when reflecting into screen coordinates.
            const auto geometry = arcFromAngles({arc.center.x, arc.center.y}, arc.radiusPx, -arc.endAngle, -arc.startAngle);
            addPolyline(scene_, markers_, tessellation::tessellateArc(geometry, tolerancePx), stroke);
        }
    }
}
