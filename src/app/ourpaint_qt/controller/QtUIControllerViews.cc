#include "QtUIControllerPrivate.h"

#include <algorithm>
#include <vector>

#include "viewport/QtViewport.h"

using namespace QtApp::Private;
void QtApp::QtUIController::handleActiveDocumentChanged(
    const UI::DocumentID documentId) {
    startPageVisible_ = false;
    if (documentId == 0) {
        mainActiveView_ = app::InvalidViewId;
        controller_.setActiveDocumentView(app::InvalidViewId);
        return;
    }

    const app::ViewId view = static_cast<app::ViewId>(documentId);
    if (!isOpen(documentId)) {
        return;
    }

    controller_.setActiveDocumentView(view);
    if (mainWindowViews_.contains(view)) {
        mainActiveView_ = view;
        app::ViewportController* const viewport = controller_.findViewport(view);
        if (mainRenderer_ && viewport != nullptr) {
            mainRenderer_->showViewport(viewport);
            if (const auto tool = controller_.activeToolId(view)) {
                presentActiveTool({*tool});
            }
        }
    }
}

void QtApp::QtUIController::ensureMainRenderer() {
    if (mainRenderer_) {
        return;
    }
    mainRenderer_ = createRenderer();
    mainRenderer_->activated = [this]() {
        if (mainWindowViews_.contains(mainActiveView_)) {
            controller_.setActiveDocumentView(mainActiveView_);
        }
    };
    mainRenderer_->mouseStopped = [this]() {
        if (mainWindowViews_.contains(mainActiveView_)) {
            controller_.selectActiveObjects(mainActiveView_);
        }
    };
    uiManager_.setMainEditorWindowRender(mainRenderer_);
}

QtApp::QtViewport* QtApp::QtUIController::createRenderer() {
    auto *renderer = new QtApp::QtViewport;
    return renderer;
}

#ifndef OURPAINT_WASM
void QtApp::QtUIController::handleLightEditorCloseRequested(
    const UI::DocumentID documentId) {
    const app::ViewId view = static_cast<app::ViewId>(documentId);
    if (!lightWindowViews_.contains(view) || pendingCloseIntents_.contains(documentId)) {
        return;
    }

    if (isDocumentModified(documentId)) {
        requestCloseConfirmation(documentId, CloseIntent::LightEditor);
        return;
    }
    returnDocumentToMain(documentId);
}
#endif

void QtApp::QtUIController::closeDocument(const UI::DocumentID documentId) {
    const app::ViewId view = static_cast<app::ViewId>(documentId);
    if (!mainWindowViews_.contains(view) || pendingCloseIntents_.contains(documentId)) {
        return;
    }

    if (isDocumentModified(documentId)) {
        requestCloseConfirmation(documentId, CloseIntent::MainDocument);
        return;
    }
    closeDocumentNow(documentId);
}

void QtApp::QtUIController::closeDocumentNow(const UI::DocumentID documentId) {
    const app::ViewId view = static_cast<app::ViewId>(documentId);
    if (!mainWindowViews_.contains(view)) {
        return;
    }

    const app::DocumentId appDocumentId = controller_.documentOf(view);
    if (appDocumentId == app::InvalidDocumentId) {
        return;
    }
    const auto openViews = controller_.documentViews(appDocumentId);
    const auto document = findDocument(documentId);
    if (document != documents_.cend()) {
        documents_.erase(document);
    }
    pendingCloseIntents_.remove(documentId);
    mainWindowViews_.removeAll(view);
    closeDocumentTab(documentId);

    if (openViews.size() <= 1) {
        controller_.closeDocument(appDocumentId);
    } else {
        controller_.closeDocumentView(view);
    }
}

#ifndef OURPAINT_WASM
void QtApp::QtUIController::returnDocumentToMain(const UI::DocumentID documentId) {
    const app::ViewId view = static_cast<app::ViewId>(documentId);
    if (!lightWindowViews_.contains(view)) {
        return;
    }

    const auto document = findDocument(documentId);
    app::ViewportController* const viewport = controller_.findViewport(view);
    if (document == documents_.cend() || viewport == nullptr) {
        return;
    }

    ensureMainRenderer();
    if (mainRenderer_.isNull()) {
        return;
    }

    const auto lightRenderer = lightWindowViews_.take(view);
    if (!lightRenderer.isNull()) {
        lightRenderer->releaseViewport(viewport);
    }
    if (!mainWindowViews_.contains(view)) {
        mainWindowViews_.append(view);
    }

    uiManager_.showDocument(*document);
    uiManager_.closeLightEditorWindow(documentId);
    mainActiveView_ = view;
    controller_.setActiveDocumentView(view);
    mainRenderer_->showViewport(viewport);
}
#endif

#ifndef OURPAINT_WASM
void QtApp::QtUIController::detachDocument(const UI::DocumentID documentId) {
    const app::ViewId view = static_cast<app::ViewId>(documentId);
    if (!mainWindowViews_.contains(view) || lightWindowViews_.contains(view)) {
        return;
    }

    const auto document = findDocument(documentId);
    app::ViewportController* const viewport = controller_.findViewport(view);
    if (document == documents_.cend() || viewport == nullptr ||
        controller_.documentOf(view) == app::InvalidDocumentId) {
        return;
    }

    ensureMainRenderer();
    if (mainRenderer_.isNull()) {
        return;
    }

    QtApp::QtViewport* const lightRenderer = createRenderer();
    lightRenderer->activated = [this, view]() {
        if (lightWindowViews_.contains(view)) {
            controller_.setActiveDocumentView(view);
        }
    };
    lightRenderer->mouseStopped = [this, view]() {
        if (lightWindowViews_.contains(view)) {
            controller_.selectActiveObjects(view);
        }
    };

    mainRenderer_->releaseViewport(viewport);
    mainWindowViews_.removeAll(view);
    if (mainActiveView_ == view) {
        mainActiveView_ = app::InvalidViewId;
    }

    lightWindowViews_.insert(view, lightRenderer);
    lightRenderer->showViewport(viewport);
    uiManager_.createAndShowLightEditorWindowWithRenderWindow(*document, lightRenderer);
    controller_.setActiveDocumentView(view);
    uiManager_.closeDocumentTab(documentId);
}
#endif

void QtApp::QtUIController::closeOpenDocument(const app::DocumentId documentId) {
    const std::vector<app::ViewId> views = controller_.documentViews(documentId);
    for (const app::ViewId view : views) {
        const UI::DocumentID uiDocumentId = static_cast<UI::DocumentID>(view);
        app::ViewportController* const viewport = controller_.findViewport(view);

        if (mainWindowViews_.contains(view)) {
            if (mainRenderer_ && viewport != nullptr) {
                mainRenderer_->releaseViewport(viewport);
            }
            mainWindowViews_.removeAll(view);
            closeDocumentTab(uiDocumentId);
        }

#ifndef OURPAINT_WASM
        const auto lightRenderer = lightWindowViews_.take(view);
        if (lightRenderer && viewport != nullptr) {
            lightRenderer->releaseViewport(viewport);
        }
        if (!lightRenderer.isNull()) {
            uiManager_.closeLightEditorWindow(uiDocumentId);
        }
#endif

        pendingCloseIntents_.remove(uiDocumentId);
        for (auto document = documents_.begin(); document != documents_.end();) {
            if (document->id == uiDocumentId) {
                document = documents_.erase(document);
            } else {
                ++document;
            }
        }
    }

    controller_.closeDocument(documentId);
}

bool QtApp::QtUIController::isOpen(const UI::DocumentID documentId) const {
    if (documentId == 0) {
        return false;
    }

    const app::ViewId view = static_cast<app::ViewId>(documentId);
    if (controller_.findViewport(view) == nullptr) {
        return false;
    }

    if (mainWindowViews_.contains(view)) {
        return !mainRenderer_.isNull();
    }

#ifndef OURPAINT_WASM
    const auto lightRenderer = lightWindowViews_.value(view);
    return !lightRenderer.isNull();
#else
    return false;
#endif
}

void QtApp::QtUIController::attach(const app::ViewId view) {
    if (view == app::InvalidViewId) {
        return;
    }

    app::ViewportController* const viewport = controller_.findViewport(view);
    const app::DocumentId documentId = controller_.documentOf(view);
    if (viewport == nullptr || documentId == app::InvalidDocumentId) {
        return;
    }

    ensureMainRenderer();
    if (mainRenderer_.isNull()) {
        return;
    }

    const UI::DocumentID uiDocumentId = static_cast<UI::DocumentID>(view);

    UI::DocumentInfo info;
    info.id = uiDocumentId;
    info.name = QString::fromStdString(controller_.documentName(documentId));

    const std::filesystem::path path = controller_.documentPath(documentId);
    if (!path.empty()) {
        info.path = pathToQString(path);
    }

    if (const int dof = controller_.getDOFs(documentId); dof >= 0) {
        info.dof = static_cast<quint64>(dof);
    }

    if (!mainWindowViews_.contains(view)) {
        mainWindowViews_.append(view);
    }
    const auto existingDocument = findDocument(uiDocumentId);
    if (existingDocument == documents_.cend()) {
        documents_.append(info);
    } else {
        *existingDocument = info;
    }

    addDocumentTab(info);
    mainRenderer_->showViewport(viewport);
    controller_.setActiveDocumentView(view);
}

void QtApp::QtUIController::handleMainEditorClosed() {
    controller_.setActiveDocumentView(app::InvalidViewId);

    const std::vector<app::DocumentId> openDocuments = controller_.documents();
    for (const app::DocumentId documentId : openDocuments) {
        closeOpenDocument(documentId);
    }

    pendingCloseIntents_.clear();
    applicationCloseQueue_.clear();
    saveAllQueue_.clear();
    applicationClosePending_ = false;
    saveAllPending_ = false;
}

#ifndef OURPAINT_WASM
void QtApp::QtUIController::handleLightEditorClosed(const UI::DocumentID documentId) {
    const app::ViewId view = static_cast<app::ViewId>(documentId);
    if (!lightWindowViews_.contains(view)) {
        return;
    }

    const auto renderer = lightWindowViews_.take(view);
    app::ViewportController* const viewport = controller_.findViewport(view);
    if (!renderer.isNull() && viewport != nullptr) {
        renderer->releaseViewport(viewport);
    }

    const app::DocumentId appDocumentId = controller_.documentOf(view);
    if (appDocumentId == app::InvalidDocumentId) {
        return;
    }

    const std::vector<app::ViewId> openViews = controller_.documentViews(appDocumentId);
    if (openViews.size() <= 1) {
        closeOpenDocument(appDocumentId);
        return;
    }

    controller_.closeDocumentView(view);
    mainWindowViews_.removeAll(view);
    pendingCloseIntents_.remove(documentId);
    for (auto document = documents_.begin(); document != documents_.end();) {
        if (document->id == documentId) {
            document = documents_.erase(document);
        } else {
            ++document;
        }
    }
}
#endif
