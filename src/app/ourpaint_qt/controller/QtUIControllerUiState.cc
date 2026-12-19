#include "QtUIController.h"

void QtApp::QtUIController::updateDof(const int dof) {
    if (dof < 0) {
        return;
    }
    uiManager_.setMainEditorDofValue(static_cast<quint64>(dof));
}

void QtApp::QtUIController::setButtonsActive(
    const QVector<UI::ActionId>& buttons, const bool active) {
    for (const UI::ActionId button : buttons) {
        uiManager_.setActionEnabled(button, active);
    }
}

void QtApp::QtUIController::setButtonsVisible(
    const QVector<UI::ActionId>& buttons, const bool visible) {
    for (const UI::ActionId button : buttons) {
        uiManager_.setActionVisible(button, visible);
    }
}

void QtApp::QtUIController::setConstraintsVisible(
    const QVector<UI::ConstraintType>& constraints, const bool visible) {
    uiManager_.setConstraintButtonsVisible(constraints, visible);
}

void QtApp::QtUIController::setOnlyConstraintsVisible(
    const QVector<UI::ConstraintType>& constraints) {
    QVector<UI::ConstraintType> allConstraints;
    for (const UI::ConstraintType constraint : UI::CONSTRAINT_TYPES) {
        allConstraints.append(constraint);
    }
    uiManager_.setConstraintButtonsVisible(allConstraints, false);
    uiManager_.setConstraintButtonsVisible(constraints, true);
}

void QtApp::QtUIController::addDocumentTab(const UI::DocumentInfo& document) {
    uiManager_.createDocumentTab(document);
}

void QtApp::QtUIController::closeDocumentTab(const UI::DocumentID documentId) {
    uiManager_.closeDocumentTab(documentId);
}

void QtApp::QtUIController::setToolNavigationPage(const UI::ToolStackPage page) {
    uiManager_.setToolNavigationPage(page);
}

void QtApp::QtUIController::setDocumentTabsVisible(const bool visible) {
    uiManager_.setEditorPanelVisible(UI::EditorPanel::DocumentTabs, visible);
}

void QtApp::QtUIController::setDocumentDof(const UI::DocumentID documentId,
                                           const int value) {
    if (value < 0) {
        return;
    }
    const quint64 uiValue = static_cast<quint64>(value);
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

        if (!document.dof.has_value() || *document.dof != uiValue) {
            document.dof = uiValue;
            uiManager_.updateDocumentTabInfo(document);
        }

#ifndef OURPAINT_WASM
        if (lightWindowViews_.contains(documentView)) {
            uiManager_.setLightEditorDofValue(document.id, uiValue);
        } else if (mainWindowViews_.contains(documentView) && mainActiveView_ == documentView) {
#else
        if (mainWindowViews_.contains(documentView) && mainActiveView_ == documentView) {
#endif
            updateDof(value);
        }
    }
}

void QtApp::QtUIController::setUiElementsEnabled(const QVector<UiElement>& elements,
                                                  const bool enabled) {
    QVector<UI::ActionId> actions;
    const auto setDocumentActionEnabled = [this, enabled](const UI::ActionId action) {
        const app::ViewId view = controller_.activeDocumentView();
        if (view != app::InvalidViewId) {
            uiManager_.setDocumentActionEnabled(static_cast<UI::DocumentID>(view), action,
                                                enabled);
        }
    };

    for (const UiElement element : elements) {
        switch (element) {
        case UiElement::FileMenuButton:
            actions.append(UI::ActionId::OpenFileMenu);
            break;
        case UiElement::ApplicationMenuButton:
            actions.append(UI::ActionId::OpenAboutMenu);
            break;
        case UiElement::CreateDocumentTabButton:
            uiManager_.setDocumentTabCreationEnabled(enabled);
            break;
        case UiElement::OpenDocumentMenuAction:
            actions.append(UI::ActionId::OpenDocumentFile);
            break;
        case UiElement::OpenScriptMenuAction:
            actions.append(UI::ActionId::OpenScriptFile);
            break;
        case UiElement::SaveDocumentMenuAction:
            actions.append(UI::ActionId::SaveDocument);
            break;
        case UiElement::SaveAllDocumentsMenuAction:
            actions.append(UI::ActionId::SaveAllDocuments);
            break;
        case UiElement::ExportMenuAction:
            actions.append(UI::ActionId::OpenExportMenu);
            break;
        case UiElement::ExportPngMenuAction:
            actions.append(UI::ActionId::ExportPng);
            break;
        case UiElement::ExportJpgMenuAction:
            actions.append(UI::ActionId::ExportJpg);
            break;
        case UiElement::ExportPdfMenuAction:
            actions.append(UI::ActionId::ExportPdf);
            break;
        case UiElement::ExportSvgMenuAction:
            actions.append(UI::ActionId::ExportSvg);
            break;
        case UiElement::ExportOurPaintMenuAction:
            actions.append(UI::ActionId::ExportOurPaint);
            break;
        case UiElement::AboutApplicationMenuAction:
            actions.append(UI::ActionId::ShowAboutApplication);
            break;
        case UiElement::UndoButton:
            setDocumentActionEnabled(UI::ActionId::Undo);
            break;
        case UiElement::RedoButton:
            setDocumentActionEnabled(UI::ActionId::Redo);
            break;
        case UiElement::DocumentTabsButton:
            actions.append(UI::ActionId::ToggleDocumentTabs);
            break;
        case UiElement::DocumentTabsPanel:
            break;
        case UiElement::SketchingNavigationButton:
            uiManager_.setToolNavigationButtonEnabled(UI::ToolStackPage::Sketching, enabled);
            break;
        case UiElement::AppearanceNavigationButton:
            uiManager_.setToolNavigationButtonEnabled(UI::ToolStackPage::Appearance, enabled);
            break;
        case UiElement::ConsoleButton:
            actions.append(UI::ActionId::ToggleConsole);
            break;
        case UiElement::ConstructionTreeButton:
            actions.append(UI::ActionId::ToggleConstructionTree);
            break;
        case UiElement::SettingsButton:
            actions.append(UI::ActionId::ToggleSettings);
            break;
        case UiElement::SelectDocumentTabAction:
            actions.append(UI::ActionId::SelectDocument);
            break;
        case UiElement::RenameDocumentTabAction:
            actions.append(UI::ActionId::RenameDocument);
            break;
        case UiElement::CloseDocumentTabAction:
            actions.append(UI::ActionId::CloseDocument);
            break;
        case UiElement::DeleteDocumentAction:
            actions.append(UI::ActionId::DeleteDocument);
            break;
#ifndef OURPAINT_WASM
        case UiElement::DetachDocumentAction:
            actions.append(UI::ActionId::DetachDocument);
            break;
        case UiElement::ReturnToMainButton:
            actions.append(UI::ActionId::ReturnDocumentToMain);
            break;
#endif
        }
    }
    setButtonsActive(actions, enabled);
}

void QtApp::QtUIController::setUiElementsActive(const QVector<UiElement>& elements,
                                                 const bool active) {
    for (const UiElement element : elements) {
        switch (element) {
        case UiElement::DocumentTabsButton:
            uiManager_.setActionActive(UI::ActionId::ToggleDocumentTabs, active);
            break;
        case UiElement::ConsoleButton:
            uiManager_.setActionActive(UI::ActionId::ToggleConsole, active);
            break;
        case UiElement::ConstructionTreeButton:
            uiManager_.setActionActive(UI::ActionId::ToggleConstructionTree, active);
            break;
        case UiElement::SettingsButton:
            uiManager_.setActionActive(UI::ActionId::ToggleSettings, active);
            break;
        case UiElement::SketchingNavigationButton:
            if (active) setToolNavigationPage(UI::ToolStackPage::Sketching);
            break;
        case UiElement::AppearanceNavigationButton:
            if (active) setToolNavigationPage(UI::ToolStackPage::Appearance);
            break;
        case UiElement::FileMenuButton:
        case UiElement::ApplicationMenuButton:
        case UiElement::CreateDocumentTabButton:
        case UiElement::OpenDocumentMenuAction:
        case UiElement::OpenScriptMenuAction:
        case UiElement::SaveDocumentMenuAction:
        case UiElement::SaveAllDocumentsMenuAction:
        case UiElement::ExportMenuAction:
        case UiElement::ExportPngMenuAction:
        case UiElement::ExportJpgMenuAction:
        case UiElement::ExportPdfMenuAction:
        case UiElement::ExportSvgMenuAction:
        case UiElement::ExportOurPaintMenuAction:
        case UiElement::AboutApplicationMenuAction:
        case UiElement::UndoButton:
        case UiElement::RedoButton:
        case UiElement::DocumentTabsPanel:
        case UiElement::SelectDocumentTabAction:
        case UiElement::RenameDocumentTabAction:
        case UiElement::CloseDocumentTabAction:
        case UiElement::DeleteDocumentAction:
#ifndef OURPAINT_WASM
        case UiElement::DetachDocumentAction:
        case UiElement::ReturnToMainButton:
#endif
            break;
        }
    }
}

void QtApp::QtUIController::setUiElementsVisible(const QVector<UiElement>& elements,
                                                  const bool visible) {
    QVector<UI::ActionId> actions;
    for (const UiElement element : elements) {
        switch (element) {
        case UiElement::FileMenuButton:
            actions.append(UI::ActionId::OpenFileMenu);
            break;
        case UiElement::ApplicationMenuButton:
            actions.append(UI::ActionId::OpenAboutMenu);
            break;
        case UiElement::CreateDocumentTabButton:
            uiManager_.setDocumentTabCreationVisible(visible);
            break;
        case UiElement::OpenDocumentMenuAction:
            actions.append(UI::ActionId::OpenDocumentFile);
            break;
        case UiElement::OpenScriptMenuAction:
            actions.append(UI::ActionId::OpenScriptFile);
            break;
        case UiElement::SaveDocumentMenuAction:
            actions.append(UI::ActionId::SaveDocument);
            break;
        case UiElement::SaveAllDocumentsMenuAction:
            actions.append(UI::ActionId::SaveAllDocuments);
            break;
        case UiElement::ExportMenuAction:
            actions.append(UI::ActionId::OpenExportMenu);
            break;
        case UiElement::ExportPngMenuAction:
            actions.append(UI::ActionId::ExportPng);
            break;
        case UiElement::ExportJpgMenuAction:
            actions.append(UI::ActionId::ExportJpg);
            break;
        case UiElement::ExportPdfMenuAction:
            actions.append(UI::ActionId::ExportPdf);
            break;
        case UiElement::ExportSvgMenuAction:
            actions.append(UI::ActionId::ExportSvg);
            break;
        case UiElement::ExportOurPaintMenuAction:
            actions.append(UI::ActionId::ExportOurPaint);
            break;
        case UiElement::AboutApplicationMenuAction:
            actions.append(UI::ActionId::ShowAboutApplication);
            break;
        case UiElement::UndoButton:
            actions.append(UI::ActionId::Undo);
            break;
        case UiElement::RedoButton:
            actions.append(UI::ActionId::Redo);
            break;
        case UiElement::DocumentTabsButton:
            actions.append(UI::ActionId::ToggleDocumentTabs);
            break;
        case UiElement::DocumentTabsPanel:
            uiManager_.setEditorPanelVisible(UI::EditorPanel::DocumentTabs, visible);
            break;
        case UiElement::SketchingNavigationButton:
            uiManager_.setToolNavigationButtonVisible(UI::ToolStackPage::Sketching, visible);
            break;
        case UiElement::AppearanceNavigationButton:
            uiManager_.setToolNavigationButtonVisible(UI::ToolStackPage::Appearance, visible);
            break;
        case UiElement::ConsoleButton:
            actions.append(UI::ActionId::ToggleConsole);
            break;
        case UiElement::ConstructionTreeButton:
            actions.append(UI::ActionId::ToggleConstructionTree);
            break;
        case UiElement::SettingsButton:
            actions.append(UI::ActionId::ToggleSettings);
            break;
        case UiElement::SelectDocumentTabAction:
            actions.append(UI::ActionId::SelectDocument);
            break;
        case UiElement::RenameDocumentTabAction:
            actions.append(UI::ActionId::RenameDocument);
            break;
        case UiElement::CloseDocumentTabAction:
            actions.append(UI::ActionId::CloseDocument);
            break;
        case UiElement::DeleteDocumentAction:
            actions.append(UI::ActionId::DeleteDocument);
            break;
#ifndef OURPAINT_WASM
        case UiElement::DetachDocumentAction:
            actions.append(UI::ActionId::DetachDocument);
            break;
        case UiElement::ReturnToMainButton:
            actions.append(UI::ActionId::ReturnDocumentToMain);
            break;
#endif
        }
    }
    setButtonsVisible(actions, visible);
}
