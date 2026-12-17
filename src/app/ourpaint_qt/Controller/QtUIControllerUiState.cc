#include "QtUIController.h"
void QtApp::QtUIController::addDocumentTab(const UI::DocumentInfo& document) {
    uiManager_.createDocumentTab(document);
}

void QtApp::QtUIController::renameDocumentTab(const UI::DocumentID documentId,
                                              const QString& name) {
    uiManager_.renameDocumentTab(documentId, name);
}

void QtApp::QtUIController::closeDocumentTab(const UI::DocumentID documentId) {
    uiManager_.closeDocumentTab(documentId);
}

// TODO: Forward these state changes to UIManager when its API is ready.

void QtApp::QtUIController::setToolNavigationPage(const UI::ToolStackPage page) {
    static_cast<void>(page);
}

void QtApp::QtUIController::setDocumentTabsVisible(const bool visible) {
    static_cast<void>(visible);
}

void QtApp::QtUIController::setDocumentDof(const UI::DocumentID documentId,
                                           const quint64 value) {
    const app::ViewId view = static_cast<app::ViewId>(documentId);
    const app::DocumentId appDocumentId = controller_.documentOf(view);
    if (appDocumentId == app::InvalidDocumentId) {
        return;
    }

    for (UI::DocumentInfo& document : documents_) {
        const app::ViewId documentView = static_cast<app::ViewId>(document.id);
        if (controller_.documentOf(documentView) != appDocumentId) {
            continue;
        }

        if (!document.dof.has_value() || *document.dof != value) {
            document.dof = value;
            uiManager_.updateDocumentTabInfo(document);
        }

        if (lightWindowViews_.contains(documentView)) {
            uiManager_.setLightEditorDofValue(document.id, value);
        } else if (mainWindowViews_.contains(documentView) && mainActiveView_ == documentView) {
            uiManager_.setMainEditorDofValue(value);
        }
    }
}

// TODO: Forward these bulk state changes to UIManager when its API is ready.

void QtApp::QtUIController::setUiElementsEnabled(const QVector<UiElement>& elements,
                                                  const bool enabled) {
    static_cast<void>(elements);
    static_cast<void>(enabled);
}

void QtApp::QtUIController::setUiElementsActive(const QVector<UiElement>& elements,
                                                 const bool active) {
    static_cast<void>(elements);
    static_cast<void>(active);
}

void QtApp::QtUIController::setUiElementsVisible(const QVector<UiElement>& elements,
                                                  const bool visible) {
    static_cast<void>(elements);
    static_cast<void>(visible);
}