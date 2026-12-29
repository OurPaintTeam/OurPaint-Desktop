#ifndef OURPAINT_RENDERER_VIEWPORT_CONTROLLER_H_
#define OURPAINT_RENDERER_VIEWPORT_CONTROLLER_H_

#include <functional>
#include <utility>

#include "../../core/Document.h"
#include "../../render/RenderScene.h"
#include "../../render/opengl/OpenGLRenderer.h"
#include "Camera.h"
#include "IViewportController.h"
#include "InputEvents.h"
#include "SketchEditor.h"
#include "render/RenderSceneBuilder.h"
#include "render/ViewportStyle.h"

namespace app {
struct ConstraintPresentationState;

// Frontend entry point for input, resize and drawing for one document view. The host
// translates native events and provides the current graphics context and render target.
// The view owns this controller and the editor state it borrows. Hosts detach before
// the view is destroyed and call shutdown() while its graphics context is current.
// Route document and toolbar commands through UIController; keep widget types out of both APIs.
class ViewportController : public IViewportController {
public:
    ViewportController(Camera& camera,
                       OverlayModel& overlay,
                       SketchEditor& session,
                       Document& document,
                       const ViewportStyle& style,
                       ConstraintLayout& constraintLayout,
                       const ConstraintPresentationState& constraintPresentation);

    bool onResize     (const input::ResizeEvent& e)      override;
    bool onMouseMove  (const input::MouseMoveEvent& e)   override;
    bool onMouseButton(const input::MouseButtonEvent& e) override;
    bool onWheel      (const input::WheelEvent& e)       override;
    bool onKey        (const input::KeyEvent& e)         override;

    void render() override;

    const Camera& camera() const { return camera_; }
    void setCamera(const render::Camera& camera);
    void resetView();
    void fitSketch();
    void setGridVisible(bool visible);
    bool gridVisible() const { return gridVisible_; }

    // Release GPU resources while this view's OpenGL context is still current.
    void shutdown() override;

    // Shared geometry may change during a gesture. The owning workspace schedules
    // redraws for sibling views without copying this view's camera or selection.
    void setSiblingRedrawCallback(std::function<void()> callback) { redrawSiblings_ = std::move(callback); }
    void requestRedraw();
    void setContinuousRedraw(bool enable);

private:
    void updateConstraintLayout();

    render::Camera& camera_;
    SketchEditor& editorSession_;
    core::Document& document_;
    ConstraintLayout& constraintLayout_;
    const ConstraintPresentationState& constraintPresentation_;

    const ViewportStyle& viewportStyle_;
    render::RenderScene renderScene_;
    RenderSceneBuilder builder_;
    render::text::TextSystem textSystem_;
    render::OpenGLRenderer renderer_;

    std::function<void()> redrawSiblings_;
    double lastX_ = 0.0;
    double lastY_ = 0.0;

    bool hasViewport_ = false;
    bool gridVisible_ = true;
    bool initialized_ = false;
};
}

#endif // ! OURPAINT_RENDERER_VIEWPORT_CONTROLLER_H_
