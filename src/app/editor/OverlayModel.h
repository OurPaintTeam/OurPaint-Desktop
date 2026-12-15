#ifndef OURPAINT_APPLICATION_OVERLAY_MODEL_H_
#define OURPAINT_APPLICATION_OVERLAY_MODEL_H_

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "RectSelectionMode.h"
#include "SelectionModel.h"
#include "SketchTypes.h"
#include "render/snap/SnapFeedback.h"

class OverlayModel {
public:
    enum class OverlayType {
        None,
        Preview,
        Selection,
        Snap,
        ConstraintHoverToObject,
    };

    struct Color {
        float r{};
        float g{};
        float b{};
        float a{};
    };

    // Marquee corners in logical pixels relative to the viewport's top left.
    struct Rect {
        float xMin{};
        float yMin{};
        float xMax{};
        float yMax{};
        app::RectSelectionMode mode = app::RectSelectionMode::Window;
    };

    struct Point {
        float x{};
        float y{};
        OverlayType type = OverlayType::Preview;
        Color color;
    };


    struct Circle {
        float cx{};
        float cy{};
        float r{};
        OverlayType type = OverlayType::Preview;
        Color color;
    };

    struct Line {
        float x1{};
        float y1{};
        float x2{};
        float y2{};
        OverlayType type = OverlayType::Preview;
        Color color;
    };

    struct Arc {
        float cx{};
        float cy{};
        float r{};
        float startAngle{};
        float endAngle{};
        OverlayType type = OverlayType::Preview;
        Color color;
    };

    struct Nurbs {
        core::sketch::NurbsCurve2 curve;
        OverlayType type = OverlayType::Preview;
        Color color;
    };

    struct {
        SelectionModel model;
        OverlayType type;
        Color color;
    } selection_;

    std::optional<Rect> selectionRect_;

    std::vector<Point> points_;
    std::vector<Line> lines_;
    std::vector<Circle> circles_;
    std::vector<Arc> arcs_;
    std::vector<Nurbs> nurbs_;
    // Pending tool operands do not change the shared user selection.
    std::vector<core::sketch::GeometryRef> constraintRefs_;

    // Transient dimension feedback, separate from selection and saved placement.
    std::optional<core::sketch::ConstraintId> hoveredDimension;
    std::optional<core::sketch::ConstraintId> draggedDimension;

    // Replaces the complete hint without touching tool preview or user selection.
    void setSnapFeedback(app::SnapFeedback feedback) { snapFeedback_ = std::move(feedback); }

    const std::optional<app::SnapFeedback>& snapFeedback() const noexcept { return snapFeedback_; }

    void clearSnap() { snapFeedback_.reset(); }

    void clearPreview() {
        points_.clear();
        lines_.clear();
        circles_.clear();
        arcs_.clear();
        nurbs_.clear();
        constraintRefs_.clear();
    }

    void clearSelection() {
        selection_.model.clear();
        selectionRect_.reset();
    }

    void clear() {
        clearPreview();
        clearSelection();
        clearSnap();
        hoveredDimension.reset();
        draggedDimension.reset();
    }

private:
    std::optional<app::SnapFeedback> snapFeedback_;
};

#endif // ! OURPAINT_APPLICATION_OVERLAY_MODEL_H_
