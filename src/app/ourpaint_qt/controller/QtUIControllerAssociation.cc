#include "QtUIControllerPrivate.h"

#include <Diagnostics/ApplicationLogger.h>
#include <Localization/TranslationManager.h>

void QtApp::QtUIController::handleProjectFileAssociationChoice(
    const bool registerAssociation, const bool dontAskAgain) {
    Settings& settings = controller_.getSettings();
    if (dontAskAgain) {
        settings.setDontAskAgainForProjectAssociation(true);
        if (!settings.save()) {
            UI::ApplicationLogger::write(
                UI::LogLevel::Warning, UI::LogCategory::Settings, this,
                QStringLiteral("Could not save the project association preference."));
        }
    }

    if (registerAssociation && !controller_.registerProjectFileAssociation()) {
        UI::ApplicationLogger::write(
            UI::LogLevel::Warning, UI::LogCategory::Startup, this,
            UI::TranslationManager::translatedText(UI::TextId::FileAssociationFailed));
    }
}