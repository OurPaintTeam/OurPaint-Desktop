#include "DocumentView.h"

using namespace app;

DocumentView::DocumentView(core::Document& document, DocumentId id, const ViewportStyle& style)
    : document_(document),
      id_(id),
      overlay_(),
      constraintPresentation_(),
      constraintLayout_(),
      editorSession_(document_, camera3D_, overlay_, constraintLayout_, constraintPresentation_),
      viewportController_(camera3D_, overlay_, editorSession_, document_, style, constraintLayout_, constraintPresentation_) {}

core::Document& DocumentView::document() noexcept {
    return document_;
}

const core::Document& DocumentView::document() const noexcept {
    return document_;
}


