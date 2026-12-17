#include "ProjectFileAssociationManager.h"

#include "ProjectFileAssociation.h"

#include <Appearance/Metrics.h>
#include <Diagnostics/ApplicationLogger.h>
#include <Localization/TranslationManager.h>
#include <Widgets/Panels/FileAssociationPanel.h>

#include <QApplication>
#include <QGuiApplication>
#include <QScreen>
#include <QTimer>

#include <utility>

QtApp::ProjectFileAssociationManager::ProjectFileAssociationManager(QObject *parent)
    : QObject(parent) {
}

void QtApp::ProjectFileAssociationManager::start(const bool isDontAsked) {
    isDontAsked_ = isDontAsked;
    if (!ProjectFileAssociation::isSupported()) {
        return;
    }
    QTimer::singleShot(0, this, [this]() {
        if (isDontAsked_ || ProjectFileAssociation::isRegistered()) {
            return;
        }
        presentPrompt();
    });
}

void QtApp::ProjectFileAssociationManager::setDontAskAgainPreferenceWriter(
    std::function<bool(bool)> writer) {
    preferenceWriter_ = std::move(writer);
}

void QtApp::ProjectFileAssociationManager::presentPrompt() {
    auto *parent = QApplication::activeWindow();
    prompt_ = new UI::FileAssociationPanel(QStringLiteral(".ourp"), parent);
    connect(prompt_, &UI::FileAssociationPanel::choiceMade,
            this, [this](const bool registerAssociation, const bool dontAskAgain) {
        if (dontAskAgain) {
            isDontAsked_ = true;
            if (!preferenceWriter_ || !preferenceWriter_(true)) {
                UI::ApplicationLogger::write(
                    UI::LogLevel::Warning, UI::LogCategory::Settings, this,
                    QStringLiteral("Could not save the project association preference."));
            }
        }
        if (registerAssociation && !ProjectFileAssociation::registerApplication()) {
            UI::ApplicationLogger::write(UI::LogLevel::Warning, UI::LogCategory::Startup, this,
                                         UI::TranslationManager::translatedText(
                                             UI::TextId::FileAssociationFailed));
        }
    });

    if (parent) {
        QPoint position = parent->mapToGlobal(parent->rect().center() - prompt_->rect().center());
        if (const auto *display = parent->screen()) {
            const QRect area = display->availableGeometry();
            position.setX(qBound(area.x(), position.x(),
                                 qMax(area.x(), area.right() - prompt_->width() +
                                                  UI::Metrics::ONE_PIXEL)));
            position.setY(qBound(area.y(), position.y(),
                                 qMax(area.y(), area.bottom() - prompt_->height() +
                                                  UI::Metrics::ONE_PIXEL)));
        }
        prompt_->move(position);
    } else if (const auto *display = QGuiApplication::primaryScreen()) {
        prompt_->move(display->availableGeometry().center() - prompt_->rect().center());
    }
    prompt_->show();
    prompt_->raise();
    prompt_->activateWindow();
}
