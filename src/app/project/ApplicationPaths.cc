#include "ApplicationPaths.h"

#include <cstdlib>

namespace {
using Path = std::filesystem::path;

constexpr auto SETTINGS_FILE_NAME = "settings.json";
constexpr auto RECENT_DOCUMENTS_FILE_NAME = "recent-documents.json";
}

std::filesystem::path app::ApplicationPaths::configurationDirectory() {
    Path root;
#ifdef _WIN32
    if (const wchar_t* const appData = _wgetenv(L"APPDATA");
        appData != nullptr && appData[0] != L'\0') {
        root = appData;
    } else if (const wchar_t* const profile = _wgetenv(L"USERPROFILE");
               profile != nullptr && profile[0] != L'\0') {
        root = Path(profile) / L"AppData" / L"Roaming";
    }
#elif defined(__APPLE__)
    if (const char* const home = std::getenv("HOME"); home != nullptr && home[0] != '\0') {
        root = Path(home) / "Library" / "Application Support";
    }
#else
    if (const char* const configHome = std::getenv("XDG_CONFIG_HOME");
        configHome != nullptr && configHome[0] != '\0' && Path(configHome).is_absolute()) {
        root = configHome;
    } else if (const char* const home = std::getenv("HOME");
               home != nullptr && home[0] != '\0') {
        root = Path(home) / ".config";
    }
#endif

    if (root.empty()) {
        return {};
    }
    return root / ApplicationPaths::organizationName() / ApplicationPaths::applicationName();
}

std::filesystem::path app::ApplicationPaths::settingsFilePath() {
    const Path directory = configurationDirectory();
    return directory.empty() ? Path{} : directory / SETTINGS_FILE_NAME;
}

std::filesystem::path app::ApplicationPaths::recentDocumentsFilePath() {
    const Path directory = configurationDirectory();
    return directory.empty() ? Path{} : directory / RECENT_DOCUMENTS_FILE_NAME;
}

std::filesystem::path app::ApplicationPaths::documentsDirectory() {
#ifdef _WIN32
    Path home;
    if (const wchar_t* const profile = _wgetenv(L"USERPROFILE");
        profile != nullptr && profile[0] != L'\0') {
        home = profile;
    } else {
        const wchar_t* const drive = _wgetenv(L"HOMEDRIVE");
        const wchar_t* const homePath = _wgetenv(L"HOMEPATH");
        if (drive != nullptr && drive[0] != L'\0' &&
            homePath != nullptr && homePath[0] != L'\0') {
            home = Path(drive) / homePath;
        }
    }
    if (!home.is_absolute()) {
        return {};
    }
    return home / L"Documents";
#else
    const char* const homeValue = std::getenv("HOME");
    if (homeValue == nullptr || homeValue[0] == '\0') {
        return {};
    }

    const Path home(homeValue);
    if (!home.is_absolute()) {
        return {};
    }

#if defined(__linux__)
    const char* const documentsValue = std::getenv("XDG_DOCUMENTS_DIR");
    if (documentsValue != nullptr && documentsValue[0] != '\0') {
        const Path documents(documentsValue);
        if (documents.is_absolute()) {
            return documents;
        }
    }
#endif

    return home / "Documents";
#endif
}