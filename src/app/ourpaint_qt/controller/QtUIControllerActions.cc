#include "QtUIControllerPrivate.h"

#include <QApplication>
#include <QCoreApplication>
#include <QMetaType>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>
#include <vector>

#include "Actions/ActionCatalog.h"
#include "Appearance/AppTheme.h"
#include "Controls/WidgetName.h"
#include "Diagnostics/ApplicationLogger.h"
#include "Localization/TranslationManager.h"
#include "viewport/QtViewport.h"
#include "snap/SnapId.h"

using namespace QtApp::Private;
namespace {
struct SnapOptionAssociation {
    UI::ConstraintOption option;
    snap::SnapId id;
    std::size_t stateIndex;
};

constexpr std::array SNAP_OPTION_ASSOCIATIONS{
    SnapOptionAssociation{UI::ConstraintOption::Coincident, snap::SnapId::Coincident, 0},
    SnapOptionAssociation{UI::ConstraintOption::Rays, snap::SnapId::Rays, 1},
    SnapOptionAssociation{UI::ConstraintOption::Concentric, snap::SnapId::Concentric, 2},
    SnapOptionAssociation{UI::ConstraintOption::Collinear, snap::SnapId::Collinear, 3},
    SnapOptionAssociation{UI::ConstraintOption::Midpoint, snap::SnapId::Midpoint, 4},
    SnapOptionAssociation{UI::ConstraintOption::Quadrants, snap::SnapId::Quadrants, 5},
    SnapOptionAssociation{UI::ConstraintOption::Parallel, snap::SnapId::Parallel, 6},
    SnapOptionAssociation{UI::ConstraintOption::Perpendicular, snap::SnapId::Perpendicular, 7},
    SnapOptionAssociation{UI::ConstraintOption::Tangent, snap::SnapId::Tangent, 8},
    SnapOptionAssociation{UI::ConstraintOption::Horizontal, snap::SnapId::Horizontal, 9},
    SnapOptionAssociation{UI::ConstraintOption::Vertical, snap::SnapId::Vertical, 10}
};

const SnapOptionAssociation* snapOptionAssociationFor(const UI::ActionId actionId) {
    const auto option = UI::constraintOptionForAction(actionId);
    if (!option) {
        return nullptr;
    }
    const auto found = std::find_if(SNAP_OPTION_ASSOCIATIONS.cbegin(),
                                    SNAP_OPTION_ASSOCIATIONS.cend(),
                                    [option](const SnapOptionAssociation& association) {
                                        return association.option == *option;
                                    });
    return found == SNAP_OPTION_ASSOCIATIONS.cend() ? nullptr : &*found;
}
} // namespace

void QtApp::QtUIController::handleParameterAccepted(
    const UI::DocumentID documentId, const UI::ConstraintType constraint,
    const double value) {
    if (!std::isfinite(value) || !isOpen(documentId)) {
        return;
    }

    const auto tool = toolIdForConstraint(constraint);
    if (!tool || !constraintNeedsParameterInput(constraint)) {
        return;
    }

    double appValue = value;

    const UI::SketchAction action = constraint;
    setToolButtonsHighlighted({action}, true);
    notifyUser(UI::TextId::NotificationToolSelected, UI::displayName(constraint),
               UI::NotificationSeverity::Info);
    selectTool(documentId, *tool, appValue);
}

void QtApp::QtUIController::handleActionRequest(const UI::ActionRequest& request) {
    if (const SnapOptionAssociation* association = snapOptionAssociationFor(request.id)) {
        const auto* change = std::get_if<UI::SettingsChangePayload>(&request.payload);
        if (change != nullptr && change->category == UI::SettingsCategory::Snap &&
            change->field == UI::settingsFieldFor(association->option) &&
            change->value.metaType().id() == QMetaType::Bool) {
            const bool enabled = change->value.toBool();
            constraintOptionsEnabled_[association->stateIndex] = enabled;
            controller_.setSnapOption(association->id, enabled);
            uiManager_.setSettings(
                makeUiSettingsData(controller_.getSettings(), constraintOptionsEnabled_));
        }
        return;
    }
    switch (request.id) {
        case UI::ActionId::CreateDocument:
            if (const auto* name = std::get_if<QString>(&request.payload)) {
                createNewDocument(*name);
            } else if (std::holds_alternative<std::monostate>(request.payload)) {
                createNewDocument();
            }
            return;
        case UI::ActionId::ActivateSketchAction:
            if (const auto* action = std::get_if<UI::SketchAction>(&request.payload)) {
                const app::ViewId view = controller_.activeDocumentView();
                if (view != app::InvalidViewId) {
                    handleToolActivatedForDocument(static_cast<UI::DocumentID>(view), *action);
                }
            } else if (const auto* documentAction =
                           std::get_if<UI::DocumentSketchPayload>(&request.payload)) {
                handleToolActivatedForDocument(documentAction->documentId, documentAction->action);
            }
            return;
        case UI::ActionId::SaveDocument: {
            UI::DocumentID documentId = 0;
            if (const auto* requestedId = std::get_if<UI::DocumentID>(&request.payload)) {
                documentId = *requestedId;
            } else {
                const app::ViewId activeView = controller_.activeDocumentView();
                if (activeView != app::InvalidViewId) {
                    documentId = static_cast<UI::DocumentID>(activeView);
                }
            }
            requestDocumentSave(documentId);
            return;
        }
        case UI::ActionId::CloseDocument:
            if (const auto* documentId = std::get_if<UI::DocumentID>(&request.payload)) {
                closeDocument(*documentId);
            }
            return;
#ifndef OURPAINT_WASM
        case UI::ActionId::ReturnDocumentToMain:
            if (const auto* documentId = std::get_if<UI::DocumentID>(&request.payload)) {
                returnDocumentToMain(*documentId);
            }
            return;
#endif
        case UI::ActionId::OpenDocumentFile:
            if (const auto *path = std::get_if<QString>(&request.payload)) {
                openDocumentFile(*path);
            }
            return;
#ifdef OURPAINT_WASM
        case UI::ActionId::DownloadDocument: {
            if (const auto* path = std::get_if<QString>(&request.payload)) {
                const auto result = controller_.downloadDocument(pathFromQString(*path));
                if (!result) {
                    notifyUser(QCoreApplication::translate(
                                   "QtUIController", "The selected file could not be downloaded."),
                               UI::NotificationSeverity::Error);
                }
                return;
            }

            UI::DocumentID documentId = 0;
            if (const auto* requestedId = std::get_if<UI::DocumentID>(&request.payload)) {
                documentId = *requestedId;
            } else {
                const app::ViewId activeView = controller_.activeDocumentView();
                if (activeView != app::InvalidViewId) {
                    documentId = static_cast<UI::DocumentID>(activeView);
                }
            }
            const auto document = findDocument(documentId);
            if (document != documents_.end()) {
                uiManager_.showDownloadDialog(*document);
            }
            return;
        }
        case UI::ActionId::DownloadAllDocuments: {
            std::vector<app::DocumentId> documentIds;
            for (const UI::DocumentInfo& document : documents_) {
                const app::DocumentId appDocumentId =
                    controller_.documentOf(static_cast<app::ViewId>(document.id));
                if (appDocumentId != app::InvalidDocumentId &&
                    std::find(documentIds.cbegin(), documentIds.cend(), appDocumentId) ==
                        documentIds.cend()) {
                    documentIds.push_back(appDocumentId);
                }
            }
            const auto result = controller_.downloadDocuments(std::move(documentIds));
            if (!result) {
                notifyUser(QCoreApplication::translate(
                               "QtUIController", "The documents could not be downloaded."),
                           UI::NotificationSeverity::Error);
            }
            return;
        }
#endif
        case UI::ActionId::SaveAllDocuments:
            beginSaveAllDocuments();
            return;
        case UI::ActionId::SelectDocument:
            if (const auto* path = std::get_if<QString>(&request.payload)) {
                openDocumentFile(*path);
            }
            return;
        case UI::ActionId::RenameDocument:
            renameDocument(request);
            return;
        case UI::ActionId::DeleteDocument:
            if (const auto* path = std::get_if<QString>(&request.payload)) {
                deleteDocument(*path);
            } else if (const auto* documentId =
                           std::get_if<UI::DocumentID>(&request.payload)) {
                deleteDocument(*documentId);
            }
            return;
#ifndef OURPAINT_WASM
        case UI::ActionId::DetachDocument:
            if (const auto* documentId = std::get_if<UI::DocumentID>(&request.payload)) {
                detachDocument(*documentId);
            }
            return;
#endif
        case UI::ActionId::UpdateSettings:
            if (const auto *settingsChange = std::get_if<UI::SettingsChangePayload>(&request.payload)) {
                handleSettingChanged(*settingsChange);
            }
            return;
        case UI::ActionId::OpenScriptFile:
            return;
        case UI::ActionId::Undo:
        case UI::ActionId::Redo: {
            const auto* requestedDocumentId =
                std::get_if<UI::DocumentID>(&request.payload);
            const app::ViewId view = requestedDocumentId != nullptr
                                         ? static_cast<app::ViewId>(*requestedDocumentId)
                                         : controller_.activeDocumentView();
            const app::DocumentId documentId = controller_.documentOf(view);
            if (documentId == app::InvalidDocumentId) {
                return;
            }

            app::UIController::CancelType cancelType = request.id == UI::ActionId::Undo
                                             ? app::UIController::CancelType::Undo
                                             : app::UIController::CancelType::Redo;
            controller_.cancelActionDocument(documentId, cancelType);
            return;
        }
        case UI::ActionId::ExportPng:
        case UI::ActionId::ExportJpg:
        case UI::ActionId::ExportPdf:
        case UI::ActionId::ExportSvg:
        case UI::ActionId::ExportOurPaint: {
            const auto* requestedDocumentId =
                std::get_if<UI::DocumentID>(&request.payload);
            const app::ViewId view = requestedDocumentId != nullptr
                                         ? static_cast<app::ViewId>(*requestedDocumentId)
                                         : controller_.activeDocumentView();
            const app::DocumentId documentId = controller_.documentOf(view);
            if (documentId == app::InvalidDocumentId) {
                return;
            }

            app::UIController::FileFormat format = app::UIController::FileFormat::Png;
            switch (request.id) {
                case UI::ActionId::ExportPng:
                    format = app::UIController::FileFormat::Png;
                    break;
                case UI::ActionId::ExportJpg:
                    format = app::UIController::FileFormat::Jpg;
                    break;
                case UI::ActionId::ExportPdf:
                    format = app::UIController::FileFormat::Pdf;
                    break;
                case UI::ActionId::ExportSvg:
                    format = app::UIController::FileFormat::Svg;
                    break;
                case UI::ActionId::ExportOurPaint:
                    format = app::UIController::FileFormat::OurPaint;
                    break;
                default:
                    return;
            }
            controller_.exportDocument(documentId, format);
            return;
        }
        default:
            return;
    }
}

#ifdef OURPAINT_WASM
void QtApp::QtUIController::handleDocumentDownloadConfirmed(
    const UI::DocumentID documentId) {
    const app::ViewId view = static_cast<app::ViewId>(documentId);
    const app::DocumentId appDocumentId = controller_.documentOf(view);
    if (appDocumentId == app::InvalidDocumentId) {
        return;
    }

    const auto result = controller_.downloadDocument(appDocumentId);
    if (!result) {
        notifyUser(QCoreApplication::translate(
                       "QtUIController", "The document could not be downloaded."),
                   UI::NotificationSeverity::Error);
    }
}
#endif

void QtApp::QtUIController::handleSettingChanged(const UI::SettingsChangePayload& change) {
    const auto settingsChange = settingsChangeFromUi(change);
    if (!settingsChange.has_value()) {
        uiManager_.setSettings(makeUiSettingsData(controller_.getSettings(), constraintOptionsEnabled_));
        return;
    }

    bool saved = controller_.updateSettings(*settingsChange);
    Settings& settings = controller_.getSettings();
    if (change.field == UI::SettingsField::Language &&
        !uiManager_.setLanguage(static_cast<UI::UiLanguage>(settings.language()))) {
        settings.setLanguage(Settings::UiLanguage::English);
        saved = settings.save() && saved;
    }
    if (change.field == UI::SettingsField::Theme) {
        UI::AppTheme::applyTo(*qApp, static_cast<UI::ThemeVariant>(settings.theme()));
    } else if (change.field == UI::SettingsField::NotificationsEnabled) {
        notificationManager_.setEnabled(settings.notificationsEnabled());
    }

    uiManager_.setSettings(makeUiSettingsData(settings, constraintOptionsEnabled_));
    if (!saved) {
        UI::ApplicationLogger::write(
            UI::LogLevel::Warning, UI::LogCategory::Settings, this,
            QStringLiteral("The settings change could not be saved."));
    }
}

void QtApp::QtUIController::setToolButtonsHighlighted(const QVector<UI::SketchAction>& actions,
                                                    const bool highlighted) {
    uiManager_.setToolButtonsHighlighted(actions, highlighted);
}

void QtApp::QtUIController::handleToolActivatedForDocument(
    const UI::DocumentID documentId, const UI::SketchAction action) {
    if (!isOpen(documentId) || !UI::isValidSketchAction(action)) {
        return;
    }

    const auto tool = toolIdForSketchAction(action);
    if (!tool) {
        return;
    }

    if (const auto* constraint = std::get_if<UI::ConstraintType>(&action);
        constraint != nullptr && constraintNeedsParameterInput(*constraint)) {
        uiManager_.showParameterInput(documentId, *constraint);
        return;
    }

    setToolButtonsHighlighted({action}, true);
    const QString toolName = std::visit([](const auto type) {
        return UI::displayName(type);
    }, action);
    notifyUser(UI::TextId::NotificationToolSelected, toolName, UI::NotificationSeverity::Info);
    selectTool(documentId, *tool);
}

void QtApp::QtUIController::selectTool(
    const UI::DocumentID documentId, const ToolId tool, const std::optional<double> value) {
    if (!isOpen(documentId)) {
        return;
    }

    const app::ViewId view = static_cast<app::ViewId>(documentId);
    app::ViewportController* const viewport = controller_.findViewport(view);
    QtApp::QtViewport* renderer = nullptr;
    if (mainWindowViews_.contains(view)) {
        renderer = mainRenderer_.data();
    }
#ifndef OURPAINT_WASM
    else {
        renderer = lightWindowViews_.value(view).data();
    }
#endif

    if (viewport == nullptr || renderer == nullptr) {
        return;
    }

    controller_.setActiveDocumentView(view);
    controller_.selectTool(view, tool, value);
    renderer->showViewport(viewport);
}
