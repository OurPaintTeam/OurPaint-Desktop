#include "QtUIControllerPrivate.h"

#include <QMetaType>

namespace {
UI::SolverAlgorithm solverForUi(const core::sketch::SolverType solver) {
    switch (solver) {
    case core::sketch::SolverType::ML:
        return UI::SolverAlgorithm::ML;
    case core::sketch::SolverType::LevenbergMarquardt:
        return UI::SolverAlgorithm::LM;
    case core::sketch::SolverType::DogLeg:
        return UI::SolverAlgorithm::DogLeg;
    case core::sketch::SolverType::Newton:
        return UI::SolverAlgorithm::Newton;
    case core::sketch::SolverType::GaussNewton:
        return UI::SolverAlgorithm::NewtonGauss;
    default:
        return UI::SolverAlgorithm::LM;
    }
}

std::optional<core::sketch::SolverType> solverFromUi(const UI::SolverAlgorithm solver) {
    switch (solver) {
    case UI::SolverAlgorithm::ML:
        return core::sketch::SolverType::ML;
    case UI::SolverAlgorithm::LM:
        return core::sketch::SolverType::LevenbergMarquardt;
    case UI::SolverAlgorithm::DogLeg:
        return core::sketch::SolverType::DogLeg;
    case UI::SolverAlgorithm::Newton:
        return core::sketch::SolverType::Newton;
    case UI::SolverAlgorithm::NewtonGauss:
        return core::sketch::SolverType::GaussNewton;
    }
    return std::nullopt;
}
}  // namespace

namespace QtApp::Private {
UI::SettingsData makeUiSettingsData(const Settings& settings) {
    UI::SettingsData result;
    result.setDefaultScriptsDirectory(pathToQString(settings.defaultScriptsDirectory()));
    result.setDefaultProjectsDirectory(pathToQString(settings.defaultProjectsDirectory()));
    result.setNotificationsEnabled(settings.notificationsEnabled());
    result.setHideConstraintRendering(settings.hideConstraintRendering());
    result.setSolver(solverForUi(settings.solver()));
    result.setLanguage(static_cast<UI::UiLanguage>(settings.language()));
    result.setTheme(static_cast<UI::ThemeVariant>(settings.theme()));
    result.setGridEnabled(settings.gridEnabled());
    result.setGridStep(settings.gridStep());
    result.setSnapEnabled(settings.snapEnabled());
    result.setSnapStep(settings.snapStep());
    result.setAutomaticConstraintsEnabled(settings.automaticConstraintsEnabled());
    return result;
}

std::optional<Settings::SettingsChangePayload> settingsChangeFromUi(
    const UI::SettingsChangePayload& change) {
    Settings::SettingsChangePayload result;
    switch (change.category) {
    case UI::SettingsCategory::General:
        result.category = Settings::SettingsCategory::General;
        break;
    case UI::SettingsCategory::Snap:
        result.category = Settings::SettingsCategory::Snap;
        break;
    default:
        return std::nullopt;
    }

    switch (change.field) {
    case UI::SettingsField::DefaultScriptsDirectory:
    case UI::SettingsField::DefaultProjectsDirectory:
    case UI::SettingsField::NotificationsEnabled:
    case UI::SettingsField::HideConstraintRendering:
    case UI::SettingsField::Solver:
    case UI::SettingsField::Language:
    case UI::SettingsField::Theme:
    case UI::SettingsField::GridEnabled:
    case UI::SettingsField::GridStep:
    case UI::SettingsField::SnapEnabled:
    case UI::SettingsField::SnapStep:
    case UI::SettingsField::AutomaticConstraintsEnabled:
        result.field = static_cast<Settings::SettingsField>(change.field);
        break;
    default:
        return std::nullopt;
    }

    switch (change.field) {
    case UI::SettingsField::DefaultScriptsDirectory:
    case UI::SettingsField::DefaultProjectsDirectory:
        if (change.value.metaType().id() != QMetaType::QString) {
            return std::nullopt;
        }
        result.value = pathFromQString(change.value.toString());
        break;
    case UI::SettingsField::NotificationsEnabled:
    case UI::SettingsField::HideConstraintRendering:
    case UI::SettingsField::GridEnabled:
    case UI::SettingsField::SnapEnabled:
    case UI::SettingsField::AutomaticConstraintsEnabled:
        if (change.value.metaType().id() != QMetaType::Bool) {
            return std::nullopt;
        }
        result.value = change.value.toBool();
        break;
    case UI::SettingsField::GridStep:
    case UI::SettingsField::SnapStep: {
        bool ok = false;
        const double value = change.value.toDouble(&ok);
        if (!ok) {
            return std::nullopt;
        }
        result.value = value;
        break;
    }
    case UI::SettingsField::Solver: {
        bool ok = false;
        const int value = change.value.toInt(&ok);
        if (!ok) {
            return std::nullopt;
        }
        const auto solver = solverFromUi(static_cast<UI::SolverAlgorithm>(value));
        if (!solver.has_value()) {
            return std::nullopt;
        }
        result.value = *solver;
        break;
    }
    case UI::SettingsField::Language: {
        bool ok = false;
        const int value = change.value.toInt(&ok);
        if (!ok) {
            return std::nullopt;
        }
        switch (static_cast<UI::UiLanguage>(value)) {
        case UI::UiLanguage::English:
        case UI::UiLanguage::Russian:
        case UI::UiLanguage::Belarusian:
            result.value = static_cast<Settings::UiLanguage>(value);
            break;
        default:
            return std::nullopt;
        }
        break;
    }
    case UI::SettingsField::Theme: {
        bool ok = false;
        const int value = change.value.toInt(&ok);
        if (!ok) {
            return std::nullopt;
        }
        switch (static_cast<UI::ThemeVariant>(value)) {
        case UI::ThemeVariant::Main:
        case UI::ThemeVariant::Dark:
        case UI::ThemeVariant::Light:
            result.value = static_cast<Settings::ThemeVariant>(value);
            break;
        default:
            return std::nullopt;
        }
        break;
    }
    }
    return result;
}
}  // namespace QtApp::Private
