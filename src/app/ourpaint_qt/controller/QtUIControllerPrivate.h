#ifndef OURPAINT_APP_QT_UI_CONTROLLER_PRIVATE_H
#define OURPAINT_APP_QT_UI_CONTROLLER_PRIVATE_H

#include "QtUIController.h"

#include <array>
#include <filesystem>
#include <optional>

namespace QtApp::Private {
QString pathToQString(const std::filesystem::path& path);
std::filesystem::path pathFromQString(const QString& path);
UI::SettingsData makeUiSettingsData(
    const Settings& settings, const std::array<bool, 11>& constraintOptionsEnabled);
std::optional<Settings::SettingsChangePayload> settingsChangeFromUi(
    const UI::SettingsChangePayload& change);
std::optional<ToolId> toolIdForConstraint(UI::ConstraintType constraint);
std::optional<ToolId> toolIdForSketchAction(const UI::SketchAction& action);
bool constraintNeedsParameterInput(UI::ConstraintType constraint);
}

#endif // OURPAINT_APP_QT_UI_CONTROLLER_PRIVATE_H
