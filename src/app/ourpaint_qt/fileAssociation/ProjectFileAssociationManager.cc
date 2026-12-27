#ifndef OURPAINT_WASM
#include "ProjectFileAssociationManager.h"

#include <Widgets/Panels/FileAssociationPanel.h>

#include <QApplication>
#include <QGuiApplication>
#include <QScreen>
#include <QTimer>

namespace {
constexpr int RECT_INCLUSIVE_EDGE_OFFSET = 1;
}  // namespace

QtApp::ProjectFileAssociationManager::ProjectFileAssociationManager(QObject *parent)
    : QObject(parent) {
}

void QtApp::ProjectFileAssociationManager::showPrompt() {
    QTimer::singleShot(0, this, [this]() {
        if (!prompt_ || !prompt_->isVisible()) {
            presentPrompt();
        }
    });
}

void QtApp::ProjectFileAssociationManager::presentPrompt() {
    auto *parent = QApplication::activeWindow();
    prompt_ = new UI::FileAssociationPanel(QStringLiteral(".ourp"), parent);
    QObject::connect(prompt_, &UI::FileAssociationPanel::choiceMade,
                     this, [this](const bool registerAssociation,
                                  const bool dontAskAgain) {
        emit choiceMade(registerAssociation, dontAskAgain);
        prompt_->deleteLater();
        prompt_.clear();
    });

    if (parent) {
        QPoint position = parent->mapToGlobal(
            parent->rect().center() - prompt_->rect().center());
        if (const auto *display = parent->screen()) {
            const QRect area = display->availableGeometry();
            position.setX(qBound(area.x(), position.x(),
                                 qMax(area.x(), area.right() - prompt_->width() +
                                                  RECT_INCLUSIVE_EDGE_OFFSET)));
            position.setY(qBound(area.y(), position.y(),
                                 qMax(area.y(), area.bottom() - prompt_->height() +
                                                  RECT_INCLUSIVE_EDGE_OFFSET)));
        }
        prompt_->move(position);
    } else if (const auto *display = QGuiApplication::primaryScreen()) {
        prompt_->move(display->availableGeometry().center() - prompt_->rect().center());
    }
    prompt_->show();
    prompt_->raise();
    prompt_->activateWindow();
}
#endif