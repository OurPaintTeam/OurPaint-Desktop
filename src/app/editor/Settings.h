#ifndef OURPAINT_SETTINGS_H_
#define OURPAINT_SETTINGS_H_

#include <filesystem>
#include <variant>

#include "ApplicationPaths.h"

class Settings {
public:
    enum class SettingsCategory {
        General,
        Snap
    };

    enum class SettingsField {
        DefaultScriptsDirectory,
        DefaultProjectsDirectory,
        NotificationsEnabled,
        HideConstraintRendering,
        Solver,
        Language,
        Theme,

        // SNAP
        GridEnabled,
        GridStep,
        SnapEnabled,
        SnapStep,
        AutomaticConstraintsEnabled,
        CoincidentEnabled,
        RaysEnabled,
        ParallelEnabled,
        PerpendicularEnabled,
        TangentEnabled,
        ConcentricEnabled,
        CollinearEnabled,
        MidpointEnabled,
        QuadrantsEnabled,
        HorizontalEnabled,
        VerticalEnabled
    };

    enum class SolverAlgorithm {
        ML,
        LM,
        DogLeg,
        Newton,
        NewtonGauss
    };

    enum class UiLanguage {
        English,
        Russian,
        Belarusian
    };

    enum class ThemeVariant {
        Main,
        Dark,
        Light
    };

    struct SettingsChangePayload {
        SettingsCategory category{SettingsCategory::General};
        SettingsField field{SettingsField::DefaultProjectsDirectory};
        std::variant<std::filesystem::path, bool, double, SolverAlgorithm, UiLanguage, ThemeVariant> value;
    };

    struct GeneralSettings {
        std::filesystem::path defaultScriptsDirectory{
            app::ApplicationPaths::documentsDirectory()};
        std::filesystem::path defaultProjectsDirectory{
            app::ApplicationPaths::documentsDirectory()};
        bool notificationsEnabled{true};
        bool hideConstraintRendering{false};
        SolverAlgorithm solver{SolverAlgorithm::LM};
        UiLanguage language{UiLanguage::English};
        ThemeVariant theme{ThemeVariant::Main};
    };

    struct SnapSettings {
        bool gridEnabled{true};
        double gridStep{1.0};
        bool snapEnabled{true};
        double snapStep{1.0};
        bool automaticConstraintsEnabled{true};
        bool coincidentEnabled{true};
        bool raysEnabled{true};
        bool parallelEnabled{true};
        bool perpendicularEnabled{true};
        bool tangentEnabled{true};
        bool concentricEnabled{true};
        bool collinearEnabled{true};
        bool midpointEnabled{true};
        bool quadrantsEnabled{true};
        bool horizontalEnabled{true};
        bool verticalEnabled{true};

        static constexpr double MINIMUM_STEP = 1.0;
        static constexpr double MAXIMUM_STEP = 20.0;
    };

    struct ApplicationSettings {
        bool dontAskAgainForProjectAssociation{false};
    };

    Settings();

    static std::filesystem::path settingsFilePath();
    bool save() const;
    bool load();

    const std::filesystem::path& defaultScriptsDirectory() const noexcept;
    bool setDefaultScriptsDirectory(std::filesystem::path path);
    const std::filesystem::path& defaultProjectsDirectory() const noexcept;
    bool setDefaultProjectsDirectory(std::filesystem::path path);
    bool notificationsEnabled() const noexcept;
    void setNotificationsEnabled(bool enabled) noexcept;
    bool hideConstraintRendering() const noexcept;
    void setHideConstraintRendering(bool hidden) noexcept;
    SolverAlgorithm solver() const noexcept;
    bool setSolver(SolverAlgorithm solver) noexcept;
    UiLanguage language() const noexcept;
    bool setLanguage(UiLanguage language) noexcept;
    ThemeVariant theme() const noexcept;
    bool setTheme(ThemeVariant theme) noexcept;

    bool gridEnabled() const noexcept;
    void setGridEnabled(bool enabled) noexcept;
    double gridStep() const noexcept;
    bool setGridStep(double step) noexcept;
    bool snapEnabled() const noexcept;
    void setSnapEnabled(bool enabled) noexcept;
    double snapStep() const noexcept;
    bool setSnapStep(double step) noexcept;
    bool automaticConstraintsEnabled() const noexcept;
    void setAutomaticConstraintsEnabled(bool enabled) noexcept;
    bool coincidentEnabled() const noexcept;
    void setCoincidentEnabled(bool enabled) noexcept;
    bool raysEnabled() const noexcept;
    void setRaysEnabled(bool enabled) noexcept;
    bool parallelEnabled() const noexcept;
    void setParallelEnabled(bool enabled) noexcept;
    bool perpendicularEnabled() const noexcept;
    void setPerpendicularEnabled(bool enabled) noexcept;
    bool tangentEnabled() const noexcept;
    void setTangentEnabled(bool enabled) noexcept;
    bool concentricEnabled() const noexcept;
    void setConcentricEnabled(bool enabled) noexcept;
    bool collinearEnabled() const noexcept;
    void setCollinearEnabled(bool enabled) noexcept;
    bool midpointEnabled() const noexcept;
    void setMidpointEnabled(bool enabled) noexcept;
    bool quadrantsEnabled() const noexcept;
    void setQuadrantsEnabled(bool enabled) noexcept;
    bool horizontalEnabled() const noexcept;
    void setHorizontalEnabled(bool enabled) noexcept;
    bool verticalEnabled() const noexcept;
    void setVerticalEnabled(bool enabled) noexcept;
    bool dontAskAgainForProjectAssociation() const noexcept;
    void setDontAskAgainForProjectAssociation(bool dontAskAgain) noexcept;
    bool updateSettings(const SettingsChangePayload& payload);

private:
    GeneralSettings general_;
    SnapSettings snap_;
    ApplicationSettings application_;
};

#endif  // OURPAINT_SETTINGS_H_
