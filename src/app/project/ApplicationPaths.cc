#include "ApplicationPaths.h"

#include <cstdlib>
#include <string>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {
using Path = std::filesystem::path;

constexpr auto SETTINGS_FILE_NAME = "settings.json";
constexpr auto RECENT_DOCUMENTS_FILE_NAME = "recent-documents.json";
constexpr auto PROJECT_ICON_DIRECTORY_NAME = "Resources";
constexpr auto PROJECT_ICON_FILE_NAME = "OurPaint.svg";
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
#elif defined(__EMSCRIPTEN__)
    root = Path("/home/web_user/.config");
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
#elif defined(__EMSCRIPTEN__)
    return Path("/home/web_user/Documents");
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
std::filesystem::path app::ApplicationPaths::userDataDirectory() {
    Path root;
#ifdef _WIN32
    if (const wchar_t* const localAppData = _wgetenv(L"LOCALAPPDATA");
        localAppData != nullptr && localAppData[0] != L'\0') {
        root = localAppData;
    } else if (const wchar_t* const appData = _wgetenv(L"APPDATA");
               appData != nullptr && appData[0] != L'\0') {
        root = appData;
    }
#elif defined(__APPLE__)
    if (const char* const home = std::getenv("HOME"); home != nullptr && home[0] != '\0') {
        root = Path(home) / "Library" / "Application Support";
    }
#elif defined(__EMSCRIPTEN__)
    root = Path("/home/web_user/.local/share");
#else
    if (const char* const dataHome = std::getenv("XDG_DATA_HOME");
        dataHome != nullptr && dataHome[0] != '\0' && Path(dataHome).is_absolute()) {
        root = dataHome;
    } else if (const char* const home = std::getenv("HOME");
               home != nullptr && home[0] != '\0') {
        root = Path(home) / ".local" / "share";
    }
#endif
    return root;
}

std::filesystem::path app::ApplicationPaths::applicationExecutablePath() {
#ifdef _WIN32
    constexpr std::size_t MAX_PATH_LENGTH = 32768;
    std::vector<wchar_t> buffer(MAX_PATH_LENGTH, L'\0');
    const DWORD length = GetModuleFileNameW(
        nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (length == 0 || length >= buffer.size()) {
        return {};
    }
    return Path(std::wstring(buffer.data(), length));
#elif defined(__EMSCRIPTEN__)
    return {};  // WebAssembly has no executable file in the virtual filesystem.
#elif defined(__linux__)
    std::error_code error;
    return std::filesystem::read_symlink("/proc/self/exe", error);
#else
    return {};
#endif
}
std::filesystem::path app::ApplicationPaths::projectIconPath() {
#ifdef __EMSCRIPTEN__
    return {};  // The web UI loads its icon through web resources.
#else
    const Path executable = applicationExecutablePath();
    return executable.empty()
               ? Path{}
               : executable.parent_path() / PROJECT_ICON_DIRECTORY_NAME /
                     PROJECT_ICON_FILE_NAME;
#endif
}
