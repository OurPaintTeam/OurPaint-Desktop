#include "QtUIControllerPrivate.h"

#include <QMetaType>

namespace QtApp::Private {
UI::SettingsData makeUiSettingsData(const Settings& settings) {
    UI::SettingsData result;
    result.setDefaultScriptsDirectory(pathToQString(settings.defaultScriptsDirectory()));
    result.setDefaultProjectsDirectory(pathToQString(settings.defaultProjectsDirectory()));
    result.setNotificationsEnabled(settings.notificationsEnabled());
    result.setHideConstraintRendering(settings.hideConstraintRendering());
    result.setSolver(static_cast<UI::SolverAlgorithm>(settings.solver()));
    result.setLanguage(static_cast<UI::UiLanguage>(settings.language()));
    result.setTheme(static_cast<UI::ThemeVariant>(settings.theme()));
    result.setGridEnabled(settings.gridEnabled());
    result.setGridStep(settings.gridStep());
    result.setSnapEnabled(settings.snapEnabled());
    result.setSnapStep(settings.snapStep());
    result.setAutomaticConstraintsEnabled(settings.automaticConstraintsEnabled());
    result.setCoincidentEnabled(settings.coincidentEnabled());
    result.setRaysEnabled(settings.raysEnabled());
    result.setParallelEnabled(settings.parallelEnabled());
    result.setPerpendicularEnabled(settings.perpendicularEnabled());
    result.setTangentEnabled(settings.tangentEnabled());
    result.setConcentricEnabled(settings.concentricEnabled());
    result.setCollinearEnabled(settings.collinearEnabled());
    result.setMidpointEnabled(settings.midpointEnabled());
    result.setQuadrantsEnabled(settings.quadrantsEnabled());
    result.setHorizontalEnabled(settings.horizontalEnabled());
    result.setVerticalEnabled(settings.verticalEnabled());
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
    case UI::SettingsField::CoincidentEnabled:
    case UI::SettingsField::RaysEnabled:
    case UI::SettingsField::ParallelEnabled:
    case UI::SettingsField::PerpendicularEnabled:
    case UI::SettingsField::TangentEnabled:
    case UI::SettingsField::ConcentricEnabled:
    case UI::SettingsField::CollinearEnabled:
    case UI::SettingsField::MidpointEnabled:
    case UI::SettingsField::QuadrantsEnabled:
    case UI::SettingsField::HorizontalEnabled:
    case UI::SettingsField::VerticalEnabled:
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
    case UI::SettingsField::CoincidentEnabled:
    case UI::SettingsField::RaysEnabled:
    case UI::SettingsField::ParallelEnabled:
    case UI::SettingsField::PerpendicularEnabled:
    case UI::SettingsField::TangentEnabled:
    case UI::SettingsField::ConcentricEnabled:
    case UI::SettingsField::CollinearEnabled:
    case UI::SettingsField::MidpointEnabled:
    case UI::SettingsField::QuadrantsEnabled:
    case UI::SettingsField::HorizontalEnabled:
    case UI::SettingsField::VerticalEnabled:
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
        switch (static_cast<UI::SolverAlgorithm>(value)) {
        case UI::SolverAlgorithm::ML:
        case UI::SolverAlgorithm::LM:
        case UI::SolverAlgorithm::DogLeg:
        case UI::SolverAlgorithm::Newton:
        case UI::SolverAlgorithm::NewtonGauss:
            result.value = static_cast<Settings::SolverAlgorithm>(value);
            break;
        default:
            return std::nullopt;
        }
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
