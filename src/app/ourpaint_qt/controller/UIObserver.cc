#include "UIObserver.h"

#include "QtUIController.h"


void QtApp::UIObserver::updateDof(const int dof) {
    controller_.updateDof(dof);
}

void QtApp::UIObserver::setButtonsActive(
    const QVector<UI::ActionId>& buttons, const bool active) {
    controller_.setButtonsActive(buttons, active);
}

void QtApp::UIObserver::setButtonsVisible(
    const QVector<UI::ActionId>& buttons, const bool visible) {
    controller_.setButtonsVisible(buttons, visible);
}

void QtApp::UIObserver::setConstraintsVisible(
    const QVector<UI::ConstraintType>& constraints, const bool visible) {
    controller_.setConstraintsVisible(constraints, visible);
}

void QtApp::UIObserver::setOnlyConstraintsVisible(
    const QVector<UI::ConstraintType>& constraints) {
    controller_.setOnlyConstraintsVisible(constraints);
}

void QtApp::UIObserver::viewAboutToClose(const app::ViewId view) {
    controller_.onViewClosing(view);
}

void QtApp::UIObserver::activeViewChanged(const app::ViewId view) {
    controller_.onActiveViewChanged(view);
}

void QtApp::UIObserver::toolChanged(const app::ViewId view, const ToolId tool) {
    controller_.onSelectedToolChanged(view, tool);
}

void QtApp::UIObserver::redrawRequested(const app::ViewId view) {
    controller_.onRedrawRequested(view);
}

void QtApp::UIObserver::notifyUser(
    const QString& message, const UI::NotificationSeverity severity) {
    controller_.notifyUser(message, severity);
}

void QtApp::UIObserver::notifyUser(
    const UI::TextId textId, const QString& value,
    const UI::NotificationSeverity severity) {
    controller_.notifyUser(textId, value, severity);
}
