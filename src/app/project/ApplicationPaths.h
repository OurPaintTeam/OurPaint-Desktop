#ifndef OURPAINT_APP_APPLICATION_PATHS_H
#define OURPAINT_APP_APPLICATION_PATHS_H

#include <filesystem>

namespace app {
class ApplicationPaths final {
public:
    static constexpr const char* organizationName() noexcept { return "OurPaintTeam"; }
    static constexpr const char* applicationName() noexcept { return "OurPaint"; }
    static std::filesystem::path configurationDirectory();
    static std::filesystem::path settingsFilePath();
    static std::filesystem::path recentDocumentsFilePath();
    static std::filesystem::path documentsDirectory();
};
}

#endif  // OURPAINT_APP_APPLICATION_PATHS_H