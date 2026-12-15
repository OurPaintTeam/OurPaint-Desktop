#ifndef OURPAINT_APPLICATION_DOCUMENT_WORKSPACE_H_
#define OURPAINT_APPLICATION_DOCUMENT_WORKSPACE_H_

#include "Camera3D.h"
#include "OverlayModel.h"
#include "ViewportController.h"
#include "render/ViewportStyle.h"
#include "render/constraints/ConstraintLayout.h"
#include "render/constraints/ConstraintPresentationState.h"

namespace app {
// UIController owns the view, its document and the shared viewport style. The host borrows only the viewport
// controller and detaches while the view is still alive.
// Explicit GPU shutdown requires this view's OpenGL context to still be current.
class DocumentView {
public:
    explicit DocumentView(core::Document& document, DocumentId id, const ViewportStyle& style);

    DocumentView(const DocumentView&) = delete;
    DocumentView& operator=(const DocumentView&) = delete;
    DocumentView(DocumentView&&) = delete;
    DocumentView& operator=(DocumentView&&) = delete;

    core::Document& document() noexcept;
    const core::Document& document() const noexcept;

public:
    core::Document& document_;
    DocumentId id_;

    render::Camera3D camera3D_;
    OverlayModel overlay_;
    app::ConstraintPresentationState constraintPresentation_;
    app::ConstraintLayout constraintLayout_;
    app::SketchEditor editorSession_;
    ViewportController viewportController_;
};
}

#endif // OURPAINT_APPLICATION_DOCUMENT_WORKSPACE_H_
