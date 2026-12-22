#ifndef OURPAINT_WASM
#include "ProjectFileAssociation.h"

#include "ApplicationPaths.h"

#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#elif defined(__linux__)
#include <cerrno>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace {
#if defined(_WIN32)
constexpr wchar_t PROJECT_EXTENSION[] = L".ourp";
constexpr wchar_t PROJECT_PROG_ID[] = L"OurPaint.Project";
constexpr wchar_t PROJECT_DESCRIPTION[] = L"OurPaint Project File";
constexpr wchar_t REGISTRY_CLASSES_KEY[] = L"Software\\Classes";

std::wstring extensionRegistryPath() {
    return std::wstring(REGISTRY_CLASSES_KEY) + L"\\" + PROJECT_EXTENSION;
}

std::wstring progIdRegistryPath() {
    return std::wstring(REGISTRY_CLASSES_KEY) + L"\\" + PROJECT_PROG_ID;
}

std::filesystem::path applicationPath() {
    return app::ApplicationPaths::applicationExecutablePath();
}

std::wstring registryOpenCommand() {
    const std::filesystem::path path = applicationPath();
    if (path.empty()) {
        return {};
    }
    return L"\"" + path.native() + L"\" \"%1\"";
}

std::optional<std::wstring> readRegistryDefaultValue(const std::wstring& subkey) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, subkey.c_str(), 0, KEY_QUERY_VALUE, &key) !=
        ERROR_SUCCESS) {
        return std::nullopt;
    }

    DWORD type = 0;
    DWORD sizeInBytes = 0;
    LONG result = RegQueryValueExW(
        key, nullptr, nullptr, &type, nullptr, &sizeInBytes);
    if (result != ERROR_SUCCESS || type != REG_SZ || sizeInBytes == 0) {
        RegCloseKey(key);
        return std::nullopt;
    }

    std::vector<wchar_t> buffer(sizeInBytes / sizeof(wchar_t) + 1, L'\0');
    result = RegQueryValueExW(
        key, nullptr, nullptr, &type,
        reinterpret_cast<LPBYTE>(buffer.data()), &sizeInBytes);
    RegCloseKey(key);
    if (result != ERROR_SUCCESS || type != REG_SZ) {
        return std::nullopt;
    }
    return std::wstring(buffer.data());
}

bool writeRegistryDefaultValue(const std::wstring& subkey, const std::wstring& value) {
    HKEY key = nullptr;
    DWORD disposition = 0;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, subkey.c_str(), 0, nullptr,
                        REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &key,
                        &disposition) != ERROR_SUCCESS) {
        return false;
    }

    const DWORD sizeInBytes = static_cast<DWORD>(
        (value.size() + 1) * sizeof(wchar_t));
    const LONG result = RegSetValueExW(
        key, nullptr, 0, REG_SZ,
        reinterpret_cast<const BYTE*>(value.c_str()), sizeInBytes);
    RegCloseKey(key);
    return result == ERROR_SUCCESS;
}

bool isWindowsAssociationRegistered() {
    const auto registeredType = readRegistryDefaultValue(extensionRegistryPath());
    const auto registeredCommand = readRegistryDefaultValue(
        progIdRegistryPath() + L"\\shell\\open\\command");
    const std::wstring expectedCommand = registryOpenCommand();
    return registeredType.has_value() && *registeredType == PROJECT_PROG_ID &&
           registeredCommand.has_value() && !expectedCommand.empty() &&
           CompareStringOrdinal(registeredCommand->c_str(), -1,
                                expectedCommand.c_str(), -1, TRUE) == CSTR_EQUAL;
}

bool registerWindowsAssociation() {
    const std::filesystem::path path = applicationPath();
    const std::wstring command = registryOpenCommand();
    if (path.empty() || command.empty()) {
        return false;
    }

    const bool registered =
        writeRegistryDefaultValue(extensionRegistryPath(), PROJECT_PROG_ID) &&
        writeRegistryDefaultValue(progIdRegistryPath(), PROJECT_DESCRIPTION) &&
        writeRegistryDefaultValue(progIdRegistryPath() + L"\\DefaultIcon",
                                 path.native() + L",0") &&
        writeRegistryDefaultValue(progIdRegistryPath() + L"\\shell\\open\\command",
                                 command);
    if (!registered) {
        return false;
    }

    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    return isWindowsAssociationRegistered();
}
#elif defined(__linux__)
constexpr std::string_view PROJECT_MIME_TYPE = "application/x-ourp-project";
constexpr std::string_view DESKTOP_FILE_NAME = "OurPaint.desktop";
constexpr std::string_view MIME_PACKAGE_FILE_NAME = "ourpaint.xml";
constexpr int PROCESS_EXIT_SUCCESS = 0;
constexpr int PROCESS_EXECUTION_FAILURE = 127;
constexpr std::size_t PROCESS_OUTPUT_BUFFER_SIZE = 4096;
constexpr char DESKTOP_EXEC_BACKTICK = '\x60';

bool runProgram(const std::vector<std::string>& arguments, std::string* standardOutput = nullptr) {
    if (arguments.empty()) {
        return false;
    }

    int outputPipe[2]{-1, -1};
    if (standardOutput != nullptr && pipe(outputPipe) != 0) {
        return false;
    }

    std::vector<char*> argumentPointers;
    argumentPointers.reserve(arguments.size() + 1);
    for (const std::string& argument : arguments) {
        argumentPointers.push_back(const_cast<char*>(argument.c_str()));
    }
    argumentPointers.push_back(nullptr);

    const pid_t process = fork();
    if (process < 0) {
        if (standardOutput != nullptr) {
            close(outputPipe[0]);
            close(outputPipe[1]);
        }
        return false;
    }
    if (process == 0) {
        if (standardOutput != nullptr) {
            close(outputPipe[0]);
            if (dup2(outputPipe[1], STDOUT_FILENO) < 0) {
                _exit(PROCESS_EXECUTION_FAILURE);
            }
            close(outputPipe[1]);
        }
        execvp(argumentPointers.front(), argumentPointers.data());
        _exit(PROCESS_EXECUTION_FAILURE);
    }

    if (standardOutput != nullptr) {
        close(outputPipe[1]);
        standardOutput->clear();
        std::array<char, PROCESS_OUTPUT_BUFFER_SIZE> buffer{};
        while (true) {
            const ssize_t count = read(outputPipe[0], buffer.data(), buffer.size());
            if (count > 0) {
                standardOutput->append(buffer.data(), static_cast<std::size_t>(count));
                continue;
            }
            if (count < 0 && errno == EINTR) {
                continue;
            }
            break;
        }
        close(outputPipe[0]);
    }

    int status = 0;
    pid_t waited = -1;
    do {
        waited = waitpid(process, &status, 0);
    } while (waited < 0 && errno == EINTR);

    return waited == process && WIFEXITED(status) &&
           WEXITSTATUS(status) == PROCESS_EXIT_SUCCESS;
}

std::string desktopExecCommand() {
    const std::filesystem::path executable =
        app::ApplicationPaths::applicationExecutablePath();
    if (executable.empty()) {
        return {};
    }

    std::string escaped = "\"";
    for (const char character : executable.native()) {
        if (character == '\\' || character == '"' || character == '$' ||
            character == DESKTOP_EXEC_BACKTICK) {
            escaped.push_back('\\');
        }
        escaped.push_back(character);
        if (character == '%') {
            escaped.push_back('%');
        }
    }
    escaped.push_back('"');
    return escaped + " %f";
}

std::filesystem::path applicationsDataDirectory() {
    const std::filesystem::path dataRoot = app::ApplicationPaths::userDataDirectory();
    return dataRoot.empty() ? std::filesystem::path{} : dataRoot / "applications";
}

std::vector<std::filesystem::path> dataDirectories() {
    std::vector<std::filesystem::path> directories;
    const std::filesystem::path userData = app::ApplicationPaths::userDataDirectory();
    if (!userData.empty()) {
        directories.push_back(userData);
    }

    const char* const configuredDirectories = std::getenv("XDG_DATA_DIRS");
    const std::string values = configuredDirectories != nullptr &&
                                       configuredDirectories[0] != '\0'
                                   ? configuredDirectories
                                   : "/usr/local/share:/usr/share";
    std::size_t start = 0;
    while (start < values.size()) {
        const std::size_t end = values.find(':', start);
        const std::string value = values.substr(
            start, end == std::string::npos ? std::string::npos : end - start);
        if (!value.empty()) {
            const std::filesystem::path path(value);
            if (path.is_absolute()) {
                directories.push_back(path);
            }
        }
        if (end == std::string::npos) {
            break;
        }
        start = end + 1;
    }
    return directories;
}

bool writeTextFile(const std::filesystem::path& path, const std::string& contents) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) {
        return false;
    }
    file.write(contents.data(), static_cast<std::streamsize>(contents.size()));
    file.flush();
    return static_cast<bool>(file);
}

bool desktopFileMatchesApplication(const std::filesystem::path& path,
                                   const std::string& expectedCommand) {
    std::ifstream file(path);
    if (!file) {
        return false;
    }

    bool commandMatches = false;
    bool mimeTypeMatches = false;
    std::string line;
    while (std::getline(file, line)) {
        if (line == "Exec=" + expectedCommand) {
            commandMatches = true;
        } else if (line == "MimeType=" + std::string(PROJECT_MIME_TYPE) + ";") {
            mimeTypeMatches = true;
        }
    }
    return commandMatches && mimeTypeMatches;
}

bool isLinuxAssociationRegistered() {
    std::string desktopId;
    if (!runProgram({"xdg-mime", "query", "default", std::string(PROJECT_MIME_TYPE)},
                    &desktopId)) {
        return false;
    }
    while (!desktopId.empty() &&
           (desktopId.back() == '\n' || desktopId.back() == '\r')) {
        desktopId.pop_back();
    }
    if (desktopId.empty() ||
        std::filesystem::path(desktopId).filename().string() != desktopId) {
        return false;
    }

    const std::string expectedCommand = desktopExecCommand();
    if (expectedCommand.empty()) {
        return false;
    }
    for (const std::filesystem::path& dataDirectory : dataDirectories()) {
        const std::filesystem::path desktopFile =
            dataDirectory / "applications" / desktopId;
        if (desktopFileMatchesApplication(desktopFile, expectedCommand)) {
            return true;
        }
    }
    return false;
}

bool registerLinuxAssociation() {
    const std::filesystem::path dataRoot = app::ApplicationPaths::userDataDirectory();
    const std::filesystem::path applicationsDirectory = applicationsDataDirectory();
    const std::filesystem::path mimeDirectory = dataRoot / "mime";
    const std::filesystem::path mimePackagesDirectory = mimeDirectory / "packages";
    const std::filesystem::path iconsDirectory =
        dataRoot / "icons" / "hicolor" / "scalable" / "apps";
    const std::filesystem::path mimeIconsDirectory =
        dataRoot / "icons" / "hicolor" / "scalable" / "mimetypes";
    const std::filesystem::path iconSource = app::ApplicationPaths::projectIconPath();
    if (dataRoot.empty() || applicationsDirectory.empty() || iconSource.empty()) {
        return false;
    }

    std::error_code error;
    if (!std::filesystem::is_regular_file(iconSource, error) || error) {
        return false;
    }
    const std::array<std::filesystem::path, 4> requiredDirectories{
        applicationsDirectory, mimePackagesDirectory, iconsDirectory, mimeIconsDirectory};
    for (const std::filesystem::path& directory : requiredDirectories) {
        std::filesystem::create_directories(directory, error);
        if (error) {
            return false;
        }
    }

    const std::string command = desktopExecCommand();
    if (command.empty()) {
        return false;
    }
    const std::string desktopEntry =
        "[Desktop Entry]\n"
        "Type=Application\n"
        "Name=OurPaint\n"
        "Exec=" + command + "\n"
        "Icon=ourpaint\n"
        "Terminal=false\n"
        "Categories=Graphics;\n"
        "MimeType=" + std::string(PROJECT_MIME_TYPE) + ";\n";
    const std::string mimeDefinition =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<mime-info xmlns=\"http://www.freedesktop.org/standards/shared-mime-info\">\n"
        "  <mime-type type=\"" + std::string(PROJECT_MIME_TYPE) + "\">\n"
        "    <comment>OurPaint project</comment>\n"
        "    <icon name=\"application-x-ourp-project\"/>\n"
        "    <glob pattern=\"*.ourp\"/>\n"
        "  </mime-type>\n"
        "</mime-info>\n";

    std::filesystem::copy_file(
        iconSource, iconsDirectory / "ourpaint.svg",
        std::filesystem::copy_options::overwrite_existing, error);
    if (error) {
        return false;
    }
    error.clear();
    std::filesystem::copy_file(
        iconSource, mimeIconsDirectory / "application-x-ourp-project.svg",
        std::filesystem::copy_options::overwrite_existing, error);
    if (error) {
        return false;
    }

    if (!writeTextFile(applicationsDirectory / DESKTOP_FILE_NAME.data(), desktopEntry) ||
        !writeTextFile(mimePackagesDirectory / MIME_PACKAGE_FILE_NAME.data(), mimeDefinition) ||
        !runProgram({"update-mime-database", mimeDirectory.string()}) ||
        !runProgram({"xdg-mime", "default", std::string(DESKTOP_FILE_NAME),
                     std::string(PROJECT_MIME_TYPE)})) {
        return false;
    }
    return isLinuxAssociationRegistered();
}
#endif
}

bool app::ProjectFileAssociation::isSupported() noexcept {
#if defined(_WIN32) || defined(__linux__)
    return true;
#else
    return false;
#endif
}

bool app::ProjectFileAssociation::isRegistered() {
#if defined(_WIN32)
    return isWindowsAssociationRegistered();
#elif defined(__linux__)
    return isLinuxAssociationRegistered();
#else
    return false;
#endif
}

bool app::ProjectFileAssociation::registerApplication() {
#if defined(_WIN32)
    return registerWindowsAssociation();
#elif defined(__linux__)
    return registerLinuxAssociation();
#else
    return false;
#endif
}
#endif