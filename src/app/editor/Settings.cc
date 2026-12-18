#include "Settings.h"

#include "ApplicationPaths.h"

#include <nlohmann/json.hpp>

#include <cmath>
#include <fstream>
#include <string>
#include <system_error>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {
using Json = nlohmann::json;
using Path = std::filesystem::path;

bool validDirectoryPath(const Path& path) {
    if (path.empty()) {
        return true;
    }
    return path.is_absolute() &&
           path.native().find(Path::value_type{}) == Path::string_type::npos;
}

bool validStep(const double step) {
    return std::isfinite(step) && step >= Settings::SnapSettings::MINIMUM_STEP &&
           step <= Settings::SnapSettings::MAXIMUM_STEP;
}

std::string pathToUtf8(const Path& path) {
    const std::u8string value = path.u8string();
    return {reinterpret_cast<const char*>(value.data()), value.size()};
}

Path pathFromUtf8(const std::string& value) {
    std::u8string encoded;
    encoded.reserve(value.size());
    for (const unsigned char character : value) {
        encoded.push_back(static_cast<char8_t>(character));
    }
    return Path(encoded);
}

bool validSolver(const Settings::SolverAlgorithm solver) {
    switch (solver) {
        case Settings::SolverAlgorithm::ML:
        case Settings::SolverAlgorithm::LM:
        case Settings::SolverAlgorithm::DogLeg:
        case Settings::SolverAlgorithm::Newton:
        case Settings::SolverAlgorithm::NewtonGauss:
            return true;
    }
    return false;
}

bool validLanguage(const Settings::UiLanguage language) {
    switch (language) {
        case Settings::UiLanguage::English:
        case Settings::UiLanguage::Russian:
        case Settings::UiLanguage::Belarusian:
            return true;
    }
    return false;
}

bool validTheme(const Settings::ThemeVariant theme) {
    switch (theme) {
        case Settings::ThemeVariant::Main:
        case Settings::ThemeVariant::Dark:
        case Settings::ThemeVariant::Light:
            return true;
    }
    return false;
}

const char* solverId(const Settings::SolverAlgorithm solver) {
    switch (solver) {
        case Settings::SolverAlgorithm::ML:
            return "ml";
        case Settings::SolverAlgorithm::LM:
            return "lm";
        case Settings::SolverAlgorithm::DogLeg:
            return "dogleg";
        case Settings::SolverAlgorithm::Newton:
            return "newton";
        case Settings::SolverAlgorithm::NewtonGauss:
            return "newton_gauss";
    }
    return "";
}

bool solverFromId(const std::string& id, Settings::SolverAlgorithm& solver) {
    if (id == "ml") {
        solver = Settings::SolverAlgorithm::ML;
    } else if (id == "lm") {
        solver = Settings::SolverAlgorithm::LM;
    } else if (id == "dogleg") {
        solver = Settings::SolverAlgorithm::DogLeg;
    } else if (id == "newton") {
        solver = Settings::SolverAlgorithm::Newton;
    } else if (id == "newton_gauss") {
        solver = Settings::SolverAlgorithm::NewtonGauss;
    } else {
        return false;
    }
    return true;
}

const char* languageId(const Settings::UiLanguage language) {
    switch (language) {
        case Settings::UiLanguage::English:
            return "english";
        case Settings::UiLanguage::Russian:
            return "russian";
        case Settings::UiLanguage::Belarusian:
            return "belarusian";
    }
    return "";
}

bool languageFromId(const std::string& id, Settings::UiLanguage& language) {
    if (id == "english") {
        language = Settings::UiLanguage::English;
    } else if (id == "russian") {
        language = Settings::UiLanguage::Russian;
    } else if (id == "belarusian") {
        language = Settings::UiLanguage::Belarusian;
    } else {
        return false;
    }
    return true;
}

const char* themeId(const Settings::ThemeVariant theme) {
    switch (theme) {
        case Settings::ThemeVariant::Main:
            return "main";
        case Settings::ThemeVariant::Dark:
            return "dark";
        case Settings::ThemeVariant::Light:
            return "light";
    }
    return "";
}

bool themeFromId(const std::string& id, Settings::ThemeVariant& theme) {
    if (id == "main") {
        theme = Settings::ThemeVariant::Main;
    } else if (id == "dark") {
        theme = Settings::ThemeVariant::Dark;
    } else if (id == "light") {
        theme = Settings::ThemeVariant::Light;
    } else {
        return false;
    }
    return true;
}

}  // namespace

Settings::Settings() {
    const Path documentsDirectory = app::ApplicationPaths::documentsDirectory();
    general_.defaultScriptsDirectory = documentsDirectory;
    general_.defaultProjectsDirectory = documentsDirectory;

    load();

    if (general_.defaultScriptsDirectory.empty()) {
        general_.defaultScriptsDirectory = documentsDirectory;
    }
    if (general_.defaultProjectsDirectory.empty()) {
        general_.defaultProjectsDirectory = documentsDirectory;
    }
}

std::filesystem::path Settings::settingsFilePath() {
    return app::ApplicationPaths::settingsFilePath();
}

bool Settings::save() const {
    const Path destination = settingsFilePath();
    if (destination.empty()) {
        return false;
    }

    std::error_code error;
    std::filesystem::create_directories(destination.parent_path(), error);
    if (error) {
        return false;
    }

    Path temporary = destination;
    temporary += ".tmp";
    try {
        const Json json{
            {"version", 1},
            {"general",
             {{"defaultScriptsDirectory", pathToUtf8(general_.defaultScriptsDirectory)},
              {"defaultProjectsDirectory", pathToUtf8(general_.defaultProjectsDirectory)},
              {"notificationsEnabled", general_.notificationsEnabled},
              {"hideConstraintRendering", general_.hideConstraintRendering},
              {"solver", solverId(general_.solver)},
              {"language", languageId(general_.language)},
              {"theme", themeId(general_.theme)}}},
            {"snap",
             {{"gridEnabled", snap_.gridEnabled},
              {"gridStep", snap_.gridStep},
              {"snapEnabled", snap_.snapEnabled},
              {"snapStep", snap_.snapStep},
              {"automaticConstraintsEnabled", snap_.automaticConstraintsEnabled}}},
            {"application",
             {{"dontAskAgainForProjectAssociation",
               application_.dontAskAgainForProjectAssociation}}}};

        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) {
            return false;
        }
        const std::string contents = json.dump(2);
        output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
        output.flush();
        if (!output) {
            output.close();
            std::filesystem::remove(temporary, error);
            return false;
        }
        output.close();
        if (output.fail()) {
            std::filesystem::remove(temporary, error);
            return false;
        }

#ifdef _WIN32
        if (!MoveFileExW(temporary.c_str(), destination.c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            std::filesystem::remove(temporary, error);
            return false;
        }
#else
        std::filesystem::rename(temporary, destination, error);
        if (error) {
            std::filesystem::remove(temporary, error);
            return false;
        }
#endif
        return true;
    } catch (...) {
        std::filesystem::remove(temporary, error);
        return false;
    }
}

bool Settings::load() {
    const Path source = settingsFilePath();
    if (source.empty()) {
        return false;
    }

    std::error_code error;
    const bool exists = std::filesystem::exists(source, error);
    if (error) {
        return false;
    }
    if (!exists) {
        return true;
    }

    try {
        std::ifstream input(source, std::ios::binary);
        if (!input) {
            return false;
        }
        const Json json = Json::parse(input);
        if (!json.is_object() || json.at("version") != 1 ||
            !json.at("general").is_object() || !json.at("snap").is_object() ||
            !json.at("application").is_object()) {
            return false;
        }

        GeneralSettings general;
        SnapSettings snap;
        ApplicationSettings application;
        const Json& generalJson = json.at("general");
        general.defaultScriptsDirectory =
            pathFromUtf8(generalJson.at("defaultScriptsDirectory").get<std::string>());
        general.defaultProjectsDirectory =
            pathFromUtf8(generalJson.at("defaultProjectsDirectory").get<std::string>());
        general.notificationsEnabled = generalJson.at("notificationsEnabled").get<bool>();
        general.hideConstraintRendering =
            generalJson.at("hideConstraintRendering").get<bool>();
        if (!solverFromId(generalJson.at("solver").get<std::string>(), general.solver) ||
            !languageFromId(generalJson.at("language").get<std::string>(), general.language) ||
            !themeFromId(generalJson.at("theme").get<std::string>(), general.theme) ||
            !validDirectoryPath(general.defaultScriptsDirectory) ||
            !validDirectoryPath(general.defaultProjectsDirectory)) {
            return false;
        }

        const Json& snapJson = json.at("snap");
        snap.gridEnabled = snapJson.at("gridEnabled").get<bool>();
        snap.gridStep = snapJson.at("gridStep").get<double>();
        snap.snapEnabled = snapJson.at("snapEnabled").get<bool>();
        snap.snapStep = snapJson.at("snapStep").get<double>();
        snap.automaticConstraintsEnabled =
            snapJson.at("automaticConstraintsEnabled").get<bool>();
        if (!validStep(snap.gridStep) || !validStep(snap.snapStep)) {
            return false;
        }
        snap.gridStep = std::round(snap.gridStep);
        snap.snapStep = std::round(snap.snapStep);

        application.dontAskAgainForProjectAssociation =
            json.at("application").at("dontAskAgainForProjectAssociation").get<bool>();

        general_ = std::move(general);
        snap_ = std::move(snap);
        application_ = application;
        return true;
    } catch (...) {
        return false;
    }
}

const std::filesystem::path& Settings::defaultScriptsDirectory() const noexcept {
    return general_.defaultScriptsDirectory;
}

bool Settings::setDefaultScriptsDirectory(std::filesystem::path path) {
    if (!validDirectoryPath(path)) {
        return false;
    }
    general_.defaultScriptsDirectory = std::move(path);
    return true;
}

const std::filesystem::path& Settings::defaultProjectsDirectory() const noexcept {
    return general_.defaultProjectsDirectory;
}

bool Settings::setDefaultProjectsDirectory(std::filesystem::path path) {
    if (!validDirectoryPath(path)) {
        return false;
    }
    general_.defaultProjectsDirectory = std::move(path);
    return true;
}

bool Settings::notificationsEnabled() const noexcept { return general_.notificationsEnabled; }
void Settings::setNotificationsEnabled(const bool enabled) noexcept {
    general_.notificationsEnabled = enabled;
}

bool Settings::hideConstraintRendering() const noexcept {
    return general_.hideConstraintRendering;
}
void Settings::setHideConstraintRendering(const bool hidden) noexcept {
    general_.hideConstraintRendering = hidden;
}

Settings::SolverAlgorithm Settings::solver() const noexcept { return general_.solver; }
bool Settings::setSolver(const SolverAlgorithm solver) noexcept {
    if (!validSolver(solver)) {
        return false;
    }
    general_.solver = solver;
    return true;
}

Settings::UiLanguage Settings::language() const noexcept { return general_.language; }
bool Settings::setLanguage(const UiLanguage language) noexcept {
    if (!validLanguage(language)) {
        return false;
    }
    general_.language = language;
    return true;
}

Settings::ThemeVariant Settings::theme() const noexcept { return general_.theme; }
bool Settings::setTheme(const ThemeVariant theme) noexcept {
    if (!validTheme(theme)) {
        return false;
    }
    general_.theme = theme;
    return true;
}

bool Settings::gridEnabled() const noexcept { return snap_.gridEnabled; }
void Settings::setGridEnabled(const bool enabled) noexcept { snap_.gridEnabled = enabled; }
double Settings::gridStep() const noexcept { return snap_.gridStep; }
bool Settings::setGridStep(const double step) noexcept {
    if (!validStep(step)) {
        return false;
    }
    snap_.gridStep = std::round(step);
    return true;
}

bool Settings::snapEnabled() const noexcept { return snap_.snapEnabled; }
void Settings::setSnapEnabled(const bool enabled) noexcept { snap_.snapEnabled = enabled; }
double Settings::snapStep() const noexcept { return snap_.snapStep; }
bool Settings::setSnapStep(const double step) noexcept {
    if (!validStep(step)) {
        return false;
    }
    snap_.snapStep = std::round(step);
    return true;
}

bool Settings::automaticConstraintsEnabled() const noexcept {
    return snap_.automaticConstraintsEnabled;
}
void Settings::setAutomaticConstraintsEnabled(const bool enabled) noexcept {
    snap_.automaticConstraintsEnabled = enabled;
}

bool Settings::dontAskAgainForProjectAssociation() const noexcept {
    return application_.dontAskAgainForProjectAssociation;
}
void Settings::setDontAskAgainForProjectAssociation(const bool dontAskAgain) noexcept {
    application_.dontAskAgainForProjectAssociation = dontAskAgain;
}

bool Settings::updateSettings(const SettingsChangePayload& payload) {
    if (payload.category != SettingsCategory::General &&
        payload.category != SettingsCategory::Snap) {
        return false;
    }

    const bool isGeneralField = payload.field <= SettingsField::Theme;
    if ((payload.category == SettingsCategory::General) != isGeneralField) {
        return false;
    }

    switch (payload.field) {
    case SettingsField::DefaultScriptsDirectory:
        if (const auto* value = std::get_if<Path>(&payload.value)) {
            return setDefaultScriptsDirectory(*value);
        }
        return false;
    case SettingsField::DefaultProjectsDirectory:
        if (const auto* value = std::get_if<Path>(&payload.value)) {
            return setDefaultProjectsDirectory(*value);
        }
        return false;
    case SettingsField::NotificationsEnabled:
        if (const auto* value = std::get_if<bool>(&payload.value)) {
            setNotificationsEnabled(*value);
            return true;
        }
        return false;
    case SettingsField::HideConstraintRendering:
        if (const auto* value = std::get_if<bool>(&payload.value)) {
            setHideConstraintRendering(*value);
            return true;
        }
        return false;
    case SettingsField::Solver:
        if (const auto* value = std::get_if<SolverAlgorithm>(&payload.value)) {
            return setSolver(*value);
        }
        return false;
    case SettingsField::Language:
        if (const auto* value = std::get_if<UiLanguage>(&payload.value)) {
            return setLanguage(*value);
        }
        return false;
    case SettingsField::Theme:
        if (const auto* value = std::get_if<ThemeVariant>(&payload.value)) {
            return setTheme(*value);
        }
        return false;
    case SettingsField::GridEnabled:
    case SettingsField::SnapEnabled:
    case SettingsField::AutomaticConstraintsEnabled: {
        const auto* value = std::get_if<bool>(&payload.value);
        if (value == nullptr) {
            return false;
        }
        switch (payload.field) {
        case SettingsField::GridEnabled:
            setGridEnabled(*value);
            break;
        case SettingsField::SnapEnabled:
            setSnapEnabled(*value);
            break;
        case SettingsField::AutomaticConstraintsEnabled:
            setAutomaticConstraintsEnabled(*value);
            break;
        default:
            return false;
        }
        return true;
    }
    case SettingsField::GridStep:
        if (const auto* value = std::get_if<double>(&payload.value)) {
            return setGridStep(*value);
        }
        return false;
    case SettingsField::SnapStep:
        if (const auto* value = std::get_if<double>(&payload.value)) {
            return setSnapStep(*value);
        }
        return false;
    }
    return false;
}
