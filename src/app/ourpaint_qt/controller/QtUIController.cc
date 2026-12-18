#include "QtUIControllerPrivate.h"

#include <QApplication>
#include <QCoreApplication>
#include <QFileInfo>


#include "Appearance/AppTheme.h"
#include "Controls/WidgetName.h"
#include "Diagnostics/ApplicationLogger.h"
#include "Localization/TranslationManager.h"

using namespace QtApp::Private;

QtApp::QtUIController::QtUIController(app::UIController& controller)
    : controller_(controller),
      uiManager_(),
      notificationManager_(uiManager_) {

    UI::assignObjectName(*this, QStringLiteral("app.controller.ui"));

#ifndef OURPAINT_WASM
    QObject::connect(&associationManager_,
                     &ProjectFileAssociationManager::choiceMade,
                     this, &QtUIController::handleProjectFileAssociationChoice);
#endif

    QObject::connect(&uiManager_, &UI::UIManager::actionRequested,
                     this, &QtUIController::handleActionRequest);
#ifdef OURPAINT_WASM
    QObject::connect(&uiManager_, &UI::UIManager::documentDownloadConfirmed,
                     this, &QtUIController::handleDocumentDownloadConfirmed);
#endif

    QObject::connect(&uiManager_, &UI::UIManager::activeDocumentChanged,
                     this, &QtUIController::handleActiveDocumentChanged);

    QObject::connect(&uiManager_, &UI::UIManager::parameterAccepted,
                     this, &QtUIController::handleParameterAccepted);
    QObject::connect(&uiManager_, &UI::UIManager::startPageShown,
                     this, &QtUIController::handleStartPageShown);
    QObject::connect(&uiManager_, &UI::UIManager::recentFilesHovered, this, [this]() {
        QStringList recentFiles;
        const auto& paths = controller_.recentDocuments();
        recentFiles.reserve(static_cast<qsizetype>(paths.size()));
        for (const auto& path : paths) {
            recentFiles.push_back(pathToQString(path));
        }
        uiManager_.setRecentFiles(recentFiles);
    });
    QObject::connect(&uiManager_, &UI::UIManager::savePathSelected,
            this, &QtUIController::handleSavePathSelected);
    QObject::connect(&uiManager_, &UI::UIManager::unsavedChangesChoice,
            this, &QtUIController::handleUnsavedChangesChoice);
#ifndef OURPAINT_WASM
    QObject::connect(&uiManager_, &UI::UIManager::applicationCloseRequested,
            this, &QtUIController::handleApplicationCloseRequested);
#endif
#ifndef OURPAINT_WASM
    QObject::connect(&uiManager_, &UI::UIManager::lightEditorCloseRequested,
            this, &QtUIController::handleLightEditorCloseRequested);
#endif
#ifndef OURPAINT_WASM
    QObject::connect(&uiManager_, &UI::UIManager::editorWindowClosed, this,
                     &QtUIController::handleMainEditorClosed);
#endif
#ifndef OURPAINT_WASM
    QObject::connect(&uiManager_, &UI::UIManager::lightEditorClosed, this,
                     &QtUIController::handleLightEditorClosed);
#endif

    controller_.setObserver(&observer_);
    initObserverSignals();
}

QtApp::QtUIController::~QtUIController() {
    controller_.setObserver(nullptr);
}

void QtApp::QtUIController::start() {
    if (started_) {
        return;
    }
    started_ = true;
    UI::ApplicationLogger::write(UI::LogLevel::Info, UI::LogCategory::Startup, this,
                                 QStringLiteral("Loading settings and opening the start page"));
    Settings& settings = controller_.getSettings();
    notificationManager_.setEnabled(settings.notificationsEnabled());
    if (!uiManager_.setLanguage(static_cast<UI::UiLanguage>(settings.language()))) {
        settings.setLanguage(Settings::UiLanguage::English);
        settings.save();
    }
    UI::AppTheme::applyTo(*qApp, static_cast<UI::ThemeVariant>(settings.theme()));
    uiManager_.setSettings(makeUiSettingsData(settings, constraintOptionsEnabled_));

    ensureMainRenderer();
    uiManager_.showStartPage();
#ifndef OURPAINT_WASM
    // This is done on purpose and will be realized when the time comes.
    bool release = false;
    if (release){
        if (controller_.isProjectFileAssociationSupported() &&
           !settings.dontAskAgainForProjectAssociation() &&
           !controller_.isProjectFileAssociationRegistered()) {
            associationManager_.showPrompt();
           }
    }

#endif
}

#ifndef OURPAINT_WASM
void QtApp::QtUIController::openFilesFromCommandLine(const QStringList& paths) {
    for (const QString& path : paths) {
        if (!path.trimmed().isEmpty()) {
            openDocumentFile(QFileInfo(path).absoluteFilePath());
        }
    }
}
#endif

void QtApp::QtUIController::handleStartPageShown() {
    startPageVisible_ = true;
    startPageDocumentInfos();
    uiManager_.setStartPageDocuments(recentDocumentInfos_);
}

void QtApp::QtUIController::notifyDocumentSaved(const UI::DocumentID documentId) {
    const auto document = findDocument(documentId);
    if (document == documents_.cend()) {
        return;
    }

    notifyUser(QCoreApplication::translate("UI", "Document saved: %1").arg(document->name),
               UI::NotificationSeverity::Info);
}

void QtApp::QtUIController::notifyUser(const UI::TextId textId, const QString& value,
                                     const UI::NotificationSeverity severity) {
    notifyUser(UI::TranslationManager::translatedText(textId).arg(value), severity);
}

void QtApp::QtUIController::notifyUser(const QString& message, const UI::NotificationSeverity severity) {
    notificationManager_.enqueue(message, severity);
}
