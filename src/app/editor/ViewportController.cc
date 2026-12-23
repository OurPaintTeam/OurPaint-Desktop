#include "ViewportController.h"

#include <cmath>

#include "Document.h"
#include "render/constraints/ConstraintLayout.h"

using namespace app;

namespace {
constexpr float kInitialUnitsPerPixel = 0.01f;
}

ViewportController::ViewportController(render::Camera3D& camera,
                                       OverlayModel& overlay,
                                       SketchEditor& session,
                                       core::Document& document,
                                       const ViewportStyle& style,
                                       ConstraintLayout& constraintLayout,
                                       const ConstraintPresentationState& constraintPresentation)
    : camera_(camera),
      editorSession_(session),
      document_(document),
      constraintLayout_(constraintLayout),
      constraintPresentation_(constraintPresentation),
      viewportStyle_(style),
      builder_(session.primitives(), overlay, style, renderScene_, constraintLayout),
      textSystem_(),
      renderer_(textSystem_) {
    camera_.setPerspective();
    camera_.setStandardView(render::StandardView::Top);
    camera_.setTarget({0, 0, 0});
}

bool ViewportController::onResize(const input::ResizeEvent& e) {
    if (e.width <= 0 || e.height <= 0) {
        hasViewport_ = false;
        return false;
    }
    const auto& viewport = camera_.viewport();
    if (hasViewport_ && viewport.logicalWidth == e.width && viewport.logicalHeight == e.height && viewport.devicePixelRatio == e.devicePixelRatio) {
        return true;
    }
    const float scale = hasViewport_ ? camera_.worldUnitsPerPixel() : kInitialUnitsPerPixel;
    camera_.setViewport(e.width, e.height, e.devicePixelRatio);
    camera_.zoom(scale / camera_.worldUnitsPerPixel());
    hasViewport_ = true;
    updateConstraintLayout();
    return true;
}

void ViewportController::setCamera(const render::Camera3D& camera) {
    const auto viewport = camera_.viewport();
    camera_ = camera;
    camera_.setViewport(viewport.logicalWidth, viewport.logicalHeight, viewport.devicePixelRatio);
    requestRedraw();
}

void ViewportController::resetView() {
    camera_.setOrthographic();
    camera_.setStandardView(render::StandardView::Top);
    camera_.setTarget({0, 0, 0});
    camera_.zoom(kInitialUnitsPerPixel / camera_.worldUnitsPerPixel());
    requestRedraw();
}

void ViewportController::fitSketch() {
    auto& primitives = editorSession_.primitives();
    primitives.update();
    render::AABB bounds;
    for (const auto& point : primitives.points()) {
        bounds.expand(point.position);
    }
    for (const auto& curve : primitives.curves()) {
        for (const auto& segment : primitives.segments(curve)) {
            bounds.expand(segment.start);
            bounds.expand(segment.end);
        }
    }
    camera_.fitAll(bounds);
    requestRedraw();
}

void ViewportController::setGridVisible(bool visible) {
    gridVisible_ = visible;
    builder_.setGridVisible(visible);
    requestRedraw();
}

bool ViewportController::onMouseMove(const input::MouseMoveEvent& e) {
    if (input::has_flag(e.buttons, input::MouseButton::Middle)) {
        const double dx = e.x - lastX_;
        const double dy = e.y - lastY_;

        if (input::has_flag(e.modifiers, input::Modifiers::Shift)) {
            camera_.orbit(static_cast<float>(-0.5 * dx), static_cast<float>(-0.5 * dy));
        } else {
            camera_.pan(static_cast<float>(dx), static_cast<float>(dy));
        }

        lastX_ = e.x;
        lastY_ = e.y;
        requestRedraw();
        return true;
    }

    lastX_ = e.x;
    lastY_ = e.y;

    updateConstraintLayout();
    editorSession_.activeTool()->onMouseMove(e);
    if (redrawSiblings_ && input::has_flag(e.buttons, input::MouseButton::Left)) {
        redrawSiblings_();
    }

    requestRedraw();
    return true;
}

bool ViewportController::onMouseButton(const input::MouseButtonEvent& e) {
    if (e.button == input::MouseButton::Middle) {
        lastX_ = e.x;
        lastY_ = e.y;
        if (e.action == input::MouseButtonAction::Release) {
            // Reproject any pending construction after navigation ends.
            onMouseMove({e.x, e.y, input::MouseButton::None, e.modifiers});
        }
        return true;
    }
    updateConstraintLayout();
    editorSession_.activeTool()->onMouseButton(e);
    if (redrawSiblings_) {
        redrawSiblings_();
    }

    requestRedraw();
    return true;
}

bool ViewportController::onWheel(const input::WheelEvent& e) {
    double steps = 0.0;

    if (e.isPixelPrecise) {
        steps = e.deltaY / 100.0;
    } else {
        steps = e.deltaY;
    }

    if (steps != 0.0) {
        constexpr double base = 1.2;
        const auto factor = static_cast<float>(std::pow(base, -steps));
        const auto anchor = camera_.isOrthographic() ? std::nullopt : editorSession_.projection().screenToSketch({e.x, e.y});
        if (anchor) {
            // Scale the camera about the point on the sketch, even when it is off the target plane.
            const auto point = SketchProjection::sketchToWorld(*anchor);
            const float distance = camera_.distance();
            camera_.zoom(factor);
            camera_.setTarget(point + (camera_.target() - point) * (camera_.distance() / distance));
        } else {
            camera_.zoomToCursor(factor, glm::vec2(e.x, e.y));
        }
    }

    updateConstraintLayout();
    requestRedraw();
    return true;
}

#include <iostream>
bool ViewportController::onKey(const input::KeyEvent& e) {
    if (e.key == input::KeyCode::Z && input::has_flag(e.modifiers, input::Modifiers::Ctrl) && e.action == input::KeyAction::Press) {
        if (editorSession_.activeToolId() == ToolId::Polyline) {
            editorSession_.activeTool()->cancel();
        }
        if (input::has_flag(e.modifiers, input::Modifiers::Shift)) {
            document_.sketch().redo();
        } else {
            document_.sketch().undo();
        }
    }

    updateConstraintLayout();
    editorSession_.activeTool()->onKey(e);

    if (e.key == input::KeyCode::Escape && e.action == input::KeyAction::Press) {
        if (!editorSession_.activeTool()->cancel()) {
            editorSession_.selectTool(ToolId::Cursor);
        }
    }

    const float rotSpeed = 5.0f;
    if (e.key == input::KeyCode::D) {
        camera_.orbit(+rotSpeed, 0);
    }
    if (e.key == input::KeyCode::A) {
        camera_.orbit(-rotSpeed, 0);
    }
    if (e.key == input::KeyCode::S) {
        camera_.orbit(0, +rotSpeed);
    }
    if (e.key == input::KeyCode::W) {
        camera_.orbit(0, -rotSpeed);
    }

    if (redrawSiblings_) {
        redrawSiblings_();
    }
    requestRedraw();
    return true;
}

void ViewportController::render() {
    if (!hasViewport_) {
        return;
    }
    if (!initialized_) {
        initialized_ = renderer_.init();
        if (!initialized_) {
            return;
        }
    }
    const auto& viewport = camera_.viewport();
    renderer_.resize(viewport.framebufferWidth(), viewport.framebufferHeight());
    updateConstraintLayout();
    builder_.rebuild();
    renderer_.render(renderScene_.renderData(), camera_);
}

void ViewportController::shutdown() {
    if (initialized_) {
        renderer_.shutdown();
        initialized_ = false;
    }
}

void ViewportController::updateConstraintLayout() {
    constraintLayout_.rebuild(document_.sketch(), editorSession_.projection(), viewportStyle_.constraintMarker, constraintPresentation_);
}

void ViewportController::requestRedraw() { dirty_ = true; }

void ViewportController::setContinuousRedraw(bool enable) { continuousRedraw_ = enable; }
