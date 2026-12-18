#include "QtUIControllerPrivate.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QSet>
#include <QStandardPaths>

#include <system_error>

#include "Localization/TranslationManager.h"
#include "viewport/QtViewport.h"

using namespace QtApp::Private;
void QtApp::QtUIController::handleApplicationCloseRequested() {
    if (applicationClosePending_) {
        return;
    }

    applicationClosePending_ = true;
    applicationCloseQueue_.clear();
    QSet<app::DocumentId> queuedDocuments;
    const auto enqueueModifiedDocument = [this, &queuedDocuments](
        const UI::DocumentID documentId) {
        if (!isOpen(documentId)) {
            return;
        }

        const app::ViewId view = static_cast<app::ViewId>(documentId);
        const app::DocumentId appDocumentId = controller_.documentOf(view);
        if (appDocumentId == app::InvalidDocumentId || queuedDocuments.contains(appDocumentId) ||
            !controller_.documentModified(appDocumentId)) {
            return;
        }

        queuedDocuments.insert(appDocumentId);
        applicationCloseQueue_.enqueue(documentId);
    };

    const app::ViewId activeView = controller_.activeDocumentView();
    if (activeView != app::InvalidViewId) {
        enqueueModifiedDocument(static_cast<UI::DocumentID>(activeView));
    }

    for (const UI::DocumentInfo& document : documents_) {
        enqueueModifiedDocument(document.id);
    }

    controller_.saveSetting();
    processApplicationClose();
}

void QtApp::QtUIController::finishCloseIntent(const UI::DocumentID documentId,
                                            const CloseIntent closeIntent) {
    switch (closeIntent) {
        case CloseIntent::None:
            return;
        case CloseIntent::MainDocument:
            closeDocumentNow(documentId);
            return;
        case CloseIntent::LightEditor:
            returnDocumentToMain(documentId);
            return;
        case CloseIntent::Application:
            if (applicationClosePending_ && !applicationCloseQueue_.isEmpty() &&
                applicationCloseQueue_.head() == documentId) {
                applicationCloseQueue_.dequeue();
                const app::ViewId view = static_cast<app::ViewId>(documentId);
                const app::DocumentId appDocumentId = controller_.documentOf(view);
                if (appDocumentId != app::InvalidDocumentId) {
                    closeOpenDocument(appDocumentId);
                }
                processApplicationClose();
            }
            return;
    }
}

void QtApp::QtUIController::processApplicationClose() {
    if (!applicationClosePending_) {
        return;
    }

    while (!applicationCloseQueue_.isEmpty()) {
        const UI::DocumentID documentId = applicationCloseQueue_.head();
        if (!isOpen(documentId)) {
            applicationCloseQueue_.dequeue();
            continue;
        }
        if (!isDocumentModified(documentId)) {
            applicationCloseQueue_.dequeue();
            continue;
        }

        const app::ViewId view = static_cast<app::ViewId>(documentId);
        if (mainWindowViews_.contains(view)) {
            if (!uiManager_.activateDocumentTab(documentId)) {
                controller_.setActiveDocumentView(view);
            }
        } else {
            controller_.setActiveDocumentView(view);
            const auto renderer = lightWindowViews_.value(view);
            if (!renderer.isNull()) {
                renderer->requestActivate();
            }
        }

        requestCloseConfirmation(documentId, CloseIntent::Application);
        return;
    }

    applicationClosePending_ = false;
    uiManager_.approveApplicationClose();
}

void QtApp::QtUIController::handleUnsavedChangesChoice(
    const UI::DocumentID documentId, const UI::UnsavedChangesChoice choice) {
    const auto intent = pendingCloseIntents_.constFind(documentId);
    if (intent == pendingCloseIntents_.cend()) {
        const bool currentSaveAllDocument =
            saveAllPending_ && !saveAllQueue_.isEmpty() &&
            saveAllQueue_.head() == documentId;
        if (!currentSaveAllDocument) {
            return;
        }

        switch (choice) {
            case UI::UnsavedChangesChoice::Save:
                requestDocumentSave(documentId);
                return;
            case UI::UnsavedChangesChoice::Discard:
                finishSaveAllDocument(documentId);
                return;
            case UI::UnsavedChangesChoice::Cancel:
                saveAllPending_ = false;
                saveAllQueue_.clear();
                return;
        }
        return;
    }

    const CloseIntent closeIntent = intent.value();
    switch (choice) {
        case UI::UnsavedChangesChoice::Save:
            requestDocumentSave(documentId, closeIntent);
            return;
        case UI::UnsavedChangesChoice::Discard:
            pendingCloseIntents_.remove(documentId);
            finishCloseIntent(documentId, closeIntent);
            return;
        case UI::UnsavedChangesChoice::Cancel:
            pendingCloseIntents_.remove(documentId);
            cancelCloseIntent(closeIntent);
            return;
    }
}

void QtApp::QtUIController::handleSavePathSelected(
    const UI::DocumentID documentId, const QString& fullPath) {
    const CloseIntent closeIntent = pendingCloseIntents_.value(documentId, CloseIntent::None);
    const auto document = findDocument(documentId);
    if (!isOpen(documentId) || document == documents_.cend()) {
        pendingCloseIntents_.remove(documentId);
        cancelCloseIntent(closeIntent);
        finishSaveAllDocument(documentId);
        return;
    }

    QString path = fullPath.trimmed();
    if (!path.isEmpty() && QFileInfo(path).suffix().isEmpty()) {
        path.append(QStringLiteral(".ourp"));
    }

    const app::ViewId view = static_cast<app::ViewId>(documentId);
    const app::DocumentId appDocumentId = controller_.documentOf(view);
    if (appDocumentId == app::InvalidDocumentId) {
        pendingCloseIntents_.remove(documentId);
        cancelCloseIntent(closeIntent);
        finishSaveAllDocument(documentId);
        return;
    }

    const auto result = controller_.saveDocumentAs(appDocumentId, pathFromQString(path));
    if (!result) {
        if (result.error().stage == app::FileStage::ValidatePath &&
            result.error().systemError == std::errc::file_exists) {
            pendingCloseIntents_.remove(documentId);
            notifyUser(QCoreApplication::translate(
                           "UI", "That path is already in use. Choose a different path."),
                       UI::NotificationSeverity::Error);
            cancelCloseIntent(closeIntent);
            finishSaveAllDocument(documentId);
            return;
        }
        if (result.error().stage == app::FileStage::ValidatePath &&
            uiManager_.showSavePathDialog(
                *document, path,
                UI::TranslationManager::translatedText(UI::TextId::InvalidSaveDocumentPath))) {
            return;
        }

        pendingCloseIntents_.remove(documentId);
        notifyUser(UI::TextId::DocumentSaveFailed, {}, UI::NotificationSeverity::Error);
        cancelCloseIntent(closeIntent);
        finishSaveAllDocument(documentId);
        return;
    }

    pendingCloseIntents_.remove(documentId);
    updateDocumentPath(documentId, result.value());
    notifyDocumentSaved(documentId);
    finishCloseIntent(documentId, closeIntent);
    finishSaveAllDocument(documentId);
}


void QtApp::QtUIController::beginSaveAllDocuments() {
    if (saveAllPending_) {
        return;
    }

    saveAllQueue_.clear();
    QSet<app::DocumentId> queuedDocuments;
    for (const UI::DocumentInfo& document : documents_) {
        if (!isOpen(document.id)) {
            continue;
        }

        const app::ViewId view = static_cast<app::ViewId>(document.id);
        const app::DocumentId appDocumentId = controller_.documentOf(view);
        if (appDocumentId == app::InvalidDocumentId || queuedDocuments.contains(appDocumentId)) {
            continue;
        }

        queuedDocuments.insert(appDocumentId);
        saveAllQueue_.enqueue(document.id);
    }

    saveAllPending_ = !saveAllQueue_.isEmpty();
    processSaveAllDocuments();
}

void QtApp::QtUIController::processSaveAllDocuments() {
    if (!saveAllPending_) {
        return;
    }

    while (!saveAllQueue_.isEmpty()) {
        const UI::DocumentID documentId = saveAllQueue_.head();
        if (!isOpen(documentId)) {
            saveAllQueue_.dequeue();
            continue;
        }

        const app::ViewId view = static_cast<app::ViewId>(documentId);
        const app::DocumentId appDocumentId = controller_.documentOf(view);
        if (appDocumentId == app::InvalidDocumentId) {
            saveAllQueue_.dequeue();
            continue;
        }

        if (controller_.documentPath(appDocumentId).empty()) {
            const auto document = findDocument(documentId);
            if (document == documents_.cend() ||
                !uiManager_.showSavePathDialog(*document, initialSavePath(*document))) {
                saveAllPending_ = false;
                saveAllQueue_.clear();
            }
            return;
        }

        const auto result = controller_.saveDocument(appDocumentId);
        if (result) {
            updateDocumentPath(documentId, result.value());
            notifyDocumentSaved(documentId);
        } else {
            notifyUser(UI::TextId::DocumentSaveFailed, {}, UI::NotificationSeverity::Error);
        }
        saveAllQueue_.dequeue();
    }

    saveAllPending_ = false;
}

void QtApp::QtUIController::finishSaveAllDocument(const UI::DocumentID documentId) {
    if (!saveAllPending_ || saveAllQueue_.isEmpty() ||
        saveAllQueue_.head() != documentId) {
        return;
    }

    saveAllQueue_.dequeue();
    processSaveAllDocuments();
}

void QtApp::QtUIController::requestDocumentSave(
    const UI::DocumentID documentId, const CloseIntent closeIntent) {
    if (!isOpen(documentId)) {
        cancelCloseIntent(closeIntent);
        return;
    }

    const auto document = findDocument(documentId);
    if (document == documents_.cend()) {
        cancelCloseIntent(closeIntent);
        return;
    }

    const app::ViewId view = static_cast<app::ViewId>(documentId);
    const app::DocumentId appDocumentId = controller_.documentOf(view);
    if (appDocumentId == app::InvalidDocumentId) {
        cancelCloseIntent(closeIntent);
        return;
    }

    if (controller_.documentPath(appDocumentId).empty()) {
        if (closeIntent != CloseIntent::None) {
            pendingCloseIntents_.insert(documentId, closeIntent);
        }
        if (!uiManager_.showSavePathDialog(*document, initialSavePath(*document))) {
            pendingCloseIntents_.remove(documentId);
            cancelCloseIntent(closeIntent);
        }
        return;
    }

    const auto result = controller_.saveDocument(appDocumentId);
    if (!result) {
        pendingCloseIntents_.remove(documentId);
        notifyUser(UI::TextId::DocumentSaveFailed, {}, UI::NotificationSeverity::Error);
        cancelCloseIntent(closeIntent);
        return;
    }

    pendingCloseIntents_.remove(documentId);
    updateDocumentPath(documentId, result.value());
    notifyDocumentSaved(documentId);
    finishCloseIntent(documentId, closeIntent);
}

void QtApp::QtUIController::requestCloseConfirmation(
    const UI::DocumentID documentId, const CloseIntent closeIntent) {
    if (!isOpen(documentId)) {
        cancelCloseIntent(closeIntent);
        return;
    }

    if (pendingCloseIntents_.contains(documentId)) {
        pendingCloseIntents_[documentId] = closeIntent;
        return;
    }

    const auto document = findDocument(documentId);
    if (document == documents_.cend()) {
        cancelCloseIntent(closeIntent);
        return;
    }

    const app::ViewId view = static_cast<app::ViewId>(documentId);
    const app::DocumentId appDocumentId = controller_.documentOf(view);
    if (appDocumentId == app::InvalidDocumentId) {
        cancelCloseIntent(closeIntent);
        return;
    }
    if (controller_.documentPath(appDocumentId).empty()) {
        requestDocumentSave(documentId, closeIntent);
        return;
    }

    pendingCloseIntents_.insert(documentId, closeIntent);
    if (!uiManager_.showUnsavedChanges(*document)) {
        pendingCloseIntents_.remove(documentId);
        cancelCloseIntent(closeIntent);
    }
}

void QtApp::QtUIController::cancelCloseIntent(const CloseIntent closeIntent) {
    if (closeIntent == CloseIntent::Application) {
        cancelApplicationClose();
    }
}

void QtApp::QtUIController::cancelApplicationClose() {
    applicationClosePending_ = false;
    applicationCloseQueue_.clear();
    for (auto iter = pendingCloseIntents_.begin(); iter != pendingCloseIntents_.end();) {
        if (iter.value() == CloseIntent::Application) {
            iter = pendingCloseIntents_.erase(iter);
        } else {
            ++iter;
        }
    }
}