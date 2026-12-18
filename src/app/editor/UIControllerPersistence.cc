#include <algorithm>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>

#include "ApplicationPaths.h"
#include "NativeFile.h"
#include "UIController.h"

namespace app {
namespace {
using Path = std::filesystem::path;

FileError invalidPath(const Path& path, std::errc code = std::errc::invalid_argument) {
    return {path, FileStage::ValidatePath, std::make_error_code(code), {}};
}

Path normalized(const Path& path, std::error_code& error) {
    const auto absolute = std::filesystem::absolute(path, error);
    return error ? Path{} : std::filesystem::weakly_canonical(absolute, error);
}

bool samePath(const Path& a, const Path& b) {
    if (a.empty() || b.empty()) {
        return false;
    }
    std::error_code error;
    if (std::filesystem::equivalent(a, b, error)) {
        return true;
    }
    const detail::FilenameLess less;
    return !less(a, b) && !less(b, a);
}

bool isTemporaryDocumentPath(const Path& path) {
#ifdef __EMSCRIPTEN__
    std::error_code error;
    const Path temporaryDirectory = std::filesystem::temp_directory_path(error);
    if (error) {
        return false;
    }
    const Path relative = path.lexically_normal().lexically_relative(
        temporaryDirectory.lexically_normal());
    if (relative.empty() || relative.is_absolute()) {
        return false;
    }
    const auto firstComponent = relative.begin();
    return firstComponent != relative.end() && *firstComponent != Path("..");
#else
    static_cast<void>(path);
    return false;
#endif
}

bool documentExtension(const Path& path) {
    auto extension = path.extension().native();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](auto c) { return c >= 'A' && c <= 'Z' ? static_cast<decltype(c)>(c + ('a' - 'A')) : c; });
    return extension == Path(".ourp").native();
}

std::string utf8(const Path& path) {
    const auto value = path.u8string();
    return {value.begin(), value.end()};
}

Path pathFromUtf8(const std::string& value) {
    std::u8string encoded;
    encoded.reserve(value.size());
    for (const unsigned char character : value) {
        encoded.push_back(static_cast<char8_t>(character));
    }
    return Path(encoded);
}

constexpr std::string_view INVALID_FILENAME_CHARACTERS = "<>:\"/\\|?*";

bool validDocumentFileName(const Path& fileName) {
    if (fileName.empty() || fileName.has_root_path() || fileName.has_parent_path() ||
        fileName.filename() != fileName || fileName == Path(".") || fileName == Path("..")) {
        return false;
    }

    const auto& native = fileName.native();
    if (native.empty() || native.back() == static_cast<Path::value_type>('.')) {
        return false;
    }

    return !std::any_of(native.cbegin(), native.cend(), [](const Path::value_type character) {
        using UnsignedCharacter = std::make_unsigned_t<Path::value_type>;
        const auto code = static_cast<std::uint32_t>(static_cast<UnsignedCharacter>(character));
        return code < 0x20u || code == 0x7fu ||
               (code < 0x80u && INVALID_FILENAME_CHARACTERS.find(static_cast<char>(code)) !=
                                    std::string_view::npos);
    });
}
}  // namespace

DocumentId UIController::addDocument(std::unique_ptr<core::Document> document, Path path) {
    auto encoded = core::persistence::encodeDocument(*document);
    if (!encoded) {
        throw std::runtime_error(encoded.error().message);
    }
    DocumentState state{std::move(path), std::move(encoded.value())};
    documents_.reserve(documents_.size() + 1);
    const auto id = manager_.openDocument(std::move(document));
    try {
        documentStates_.emplace(id, std::move(state));
    } catch (...) {
        manager_.closeDocument(id);
        throw;
    }
    documents_.push_back(id);
    return id;
}

FileResult<DocumentId> UIController::openDocument(const Path& path) {
    using Result = FileResult<DocumentId>;
    if (path.empty() || !documentExtension(path)) {
        return Result::failure(invalidPath(path));
    }

    std::error_code error;
    auto absolute = normalized(path, error);
    if (error) {
        return Result::failure({path, FileStage::ValidatePath, error, {}});
    }

    for (const auto& [id, state] : documentStates_) {
        if (samePath(state.path, absolute)) {
            if (!isTemporaryDocumentPath(absolute)) {
                rememberDocument(absolute);
            }
            return Result::success(id);
        }
    }

    auto bytes = detail::readFile(path);
    if (!bytes) {
        return Result::failure(bytes.error());
    }

    auto decoded = core::persistence::decodeDocument(bytes.value());
    if (!decoded) {
        return Result::failure({path, FileStage::Decode, {}, decoded.error()});
    }

    decoded.value()->name() = utf8(absolute.stem());
    const auto id = addDocument(std::move(decoded.value()), absolute);
    if (!isTemporaryDocumentPath(absolute)) {
        rememberDocument(absolute);
    }
    return Result::success(id);
}

Path UIController::documentPath(DocumentId id) const {
    const auto found = documentStates_.find(id);
    return found == documentStates_.end() ? Path{} : found->second.path;
}

bool UIController::documentModified(DocumentId id) const {
    const auto found = documentStates_.find(id);
    const auto* document = manager_.at(id);
    if (!document || found == documentStates_.end()) {
        return false;
    }
    // Document::isDirty() tracks mutable access, not edits since the last save.
    // Keep this check at explicit user decisions until Core exposes a content revision.
    const auto encoded = core::persistence::encodeDocument(*document);
    return !encoded || encoded.value() != found->second.savedState;
}

FileResult<Path> UIController::saveDocument(DocumentId id) { return saveDocumentAs(id, documentPath(id)); }

FileResult<Path> UIController::saveDocumentAs(DocumentId id, const Path& path) {
    using Result = FileResult<Path>;
    auto* document = manager_.at(id);
    if (!document || path.empty() || !documentExtension(path)) {
        return Result::failure(invalidPath(path));
    }
    if (auto error = detail::validateFileDestination(path)) {
        return Result::failure(*error);
    }
    std::error_code error;
    auto absolute = normalized(path, error);
    if (error) {
        return Result::failure({path, FileStage::ValidatePath, error, {}});
    }
    for (const auto& [other, state] : documentStates_) {
        if (other != id && samePath(state.path, absolute)) {
            return Result::failure(invalidPath(path, std::errc::file_exists));
        }
    }

    const auto currentState = documentStates_.find(id);
    const bool sameDestination = currentState != documentStates_.end() &&
                                samePath(currentState->second.path, absolute);
    if (!sameDestination) {
        std::error_code existsError;
        const bool destinationExists = std::filesystem::exists(absolute, existsError);
        if (existsError) {
            return Result::failure({path, FileStage::ValidatePath, existsError, {}});
        }
        if (destinationExists) {
            return Result::failure(invalidPath(path, std::errc::file_exists));
        }
    }

    const std::string previousName = document->name();
    const std::string targetName = utf8(absolute.stem());
    if (!sameDestination && targetName.empty()) {
        return Result::failure(invalidPath(path));
    }
    const bool documentNameChanged = !sameDestination && targetName != previousName;
    if (documentNameChanged) {
        document->name() = targetName;
    }

    endInteractions();
    auto encoded = core::persistence::encodeDocument(*document);
    if (!encoded) {
        if (documentNameChanged) {
            document->name() = previousName;
        }
        return Result::failure({path, FileStage::Encode, {}, encoded.error()});
    }
    // Allocate the next state before replacing the file. A failed save must not
    // change the document's destination or claim its current contents are saved.
    DocumentState next{absolute, std::move(encoded.value())};
    const auto written = detail::replaceFile(absolute, next.savedState);
    if (!written) {
        if (documentNameChanged) {
            document->name() = previousName;
        }
        return Result::failure(*written.error);
    }
    documentStates_.at(id) = std::move(next);
    rememberDocument(absolute);
    return Result::success(std::move(absolute));
}


#ifndef OURPAINT_WASM
FileResult<bool> UIController::downloadDocument(std::filesystem::path path) {}
    
FileResult<bool> UIController::downloadDocument(DocumentId document) {

}

FileResult<bool> UIController::downloadDocuments(std::vector<DocumentId> documents) {}
#endif

FileResult<bool> UIController::renameRecentDocumentFile(
    const Path& oldPath, const std::string& requestedName) {
    using Result = FileResult<bool>;

    if (oldPath.empty() || !oldPath.is_absolute() || !documentExtension(oldPath)) {
        return Result::failure(invalidPath(oldPath));
    }

    Path fileName = pathFromUtf8(requestedName);
    if (!validDocumentFileName(fileName)) {
        return Result::failure(invalidPath(oldPath));
    }
    if (!documentExtension(fileName)) {
        fileName += oldPath.extension();
    }

    const auto openId = findOpenDocument(oldPath);

    std::error_code error;
    const auto sourceStatus = std::filesystem::symlink_status(oldPath, error);
    if (error) {
        return Result::failure(FileError{oldPath, FileStage::ValidatePath, error, {}});
    }
    if (!std::filesystem::is_regular_file(sourceStatus)) {
        return Result::failure(invalidPath(oldPath, std::errc::invalid_argument));
    }

    const Path source = oldPath.lexically_normal();
    const Path target = source.parent_path() / fileName;
    if (samePath(source, target)) {
        return Result::success(false);
    }

    if (auto validation = detail::validateFileDestination(target)) {
        return Result::failure(std::move(*validation));
    }

    const auto targetStatus = std::filesystem::symlink_status(target, error);
    if (error && error != std::errc::no_such_file_or_directory) {
        return Result::failure(FileError{target, FileStage::ValidatePath, error, {}});
    }
    if (!error && targetStatus.type() != std::filesystem::file_type::not_found) {
        return Result::failure(invalidPath(target, std::errc::file_exists));
    }

    std::filesystem::rename(source, target, error);
    if (error) {
        return Result::failure(FileError{target, FileStage::Replace, error, {}});
    }

    if (openId != InvalidDocumentId) {
        documentStates_.at(openId).path = target;
        manager_.at(openId)->name() = utf8(target.stem());
    }

    replaceRecentDocumentPath(source, target);
    return Result::success(true);
}

std::optional<FileError> UIController::deleteDocumentFile(DocumentId id) {
    const auto path = documentPath(id);
    if (path.empty()) {
        return invalidPath(path);
    }

    return deleteDocumentFile(path);
}

std::optional<FileError> UIController::deleteDocumentFile(const Path& path) {
    if (path.empty() || !path.is_absolute() || !documentExtension(path)) {
        return invalidPath(path);
    }

    if (std::any_of(documentStates_.cbegin(), documentStates_.cend(),
                    [&path](const auto& entry) {
                        return samePath(entry.second.path, path);
                    })) {
        return FileError{path, FileStage::Remove,
                         std::make_error_code(std::errc::device_or_resource_busy), {}};
    }

    std::error_code error;
    const auto status = std::filesystem::symlink_status(path, error);
    if (error == std::errc::no_such_file_or_directory ||
        (!error && status.type() == std::filesystem::file_type::not_found)) {
        removeRecentDocumentPath(path);
        return {};
    }
    if (error) {
        return FileError{path, FileStage::Remove, error, {}};
    }
    if (!std::filesystem::is_regular_file(status)) {
        return FileError{path, FileStage::Remove,
                         std::make_error_code(std::errc::invalid_argument), {}};
    }

    std::filesystem::remove(path, error);
    if (error) {
        return FileError{path, FileStage::Remove, error, {}};
    }

    removeRecentDocumentPath(path);
    return {};
}

void UIController::removeRecentDocumentPath(const Path& path) {
    const auto previousSize = recentDocuments_.size();
    std::erase_if(recentDocuments_, [&](const Path& recentPath) {
        return samePath(recentPath, path);
    });
    if (recentDocuments_.size() != previousSize) {
        persistRecentDocuments();
    }
}

std::optional<FileError> UIController::start() {
    if (started_) {
        return metadataError_;
    }
    started_ = true;

    const Path metadataPath = ApplicationPaths::recentDocumentsFilePath();
    if (metadataPath.empty()) {
        return std::nullopt;
    }
    return loadApplicationMetadata(metadataPath);
}
DocumentId UIController::findOpenDocument(const Path& path) const {
    if (path.empty()) {
        return InvalidDocumentId;
    }
    for (const auto& [document, state] : documentStates_) {
        if (samePath(state.path, path)) {
            return document;
        }
    }
    return InvalidDocumentId;
}
std::optional<FileError> UIController::loadApplicationMetadata(const Path& path) {
    metadataPath_.clear();
    recentDocuments_.clear();
    metadataError_.reset();
    std::error_code error;
    const bool exists = std::filesystem::exists(path, error);
    if (error) {
        return metadataError_ = FileError{path, FileStage::Read, error, {}};
    }
    if (!exists) {
        metadataPath_ = path;
        return {};
    }
    const auto bytes = detail::readFile(path);
    if (!bytes) {
        return metadataError_ = bytes.error();
    }
    try {
        const auto json = nlohmann::json::parse(bytes.value());
        if (!json.is_object() || json.at("version") != 1 || !json.at("recentDocuments").is_array()) {
            throw std::runtime_error("Unsupported application metadata format");
        }
        std::vector<Path> recent;
        for (const auto& item : json.at("recentDocuments")) {
            const auto text = item.get<std::string>();
            auto value = Path(std::u8string(text.begin(), text.end()));
            if (!value.is_absolute() || !documentExtension(value) ||
                isTemporaryDocumentPath(value)) {
                continue;
            }
            if (std::none_of(recent.begin(), recent.end(), [&](const Path& p) { return samePath(p, value); })) {
                recent.push_back(value);
            }
            if (recent.size() == 20) {
                break;
            }
        }
        recentDocuments_ = std::move(recent);
        metadataPath_ = path;
    } catch (const std::exception& exception) {
        // Do not overwrite corrupt or future-version metadata on the next save.
        metadataError_ =
            FileError{path, FileStage::Decode, {}, core::persistence::CodecError{core::persistence::CodecErrorCode::InvalidSchema, "$", exception.what()}};
    }
    return metadataError_;
}

void UIController::rememberDocument(const Path& path) {
    std::erase_if(recentDocuments_, [&](const Path& item) { return samePath(item, path); });
    recentDocuments_.insert(recentDocuments_.begin(), path);
    if (recentDocuments_.size() > 20) {
        recentDocuments_.resize(20);
    }
    persistRecentDocuments();
}

void UIController::replaceRecentDocumentPath(const Path& oldPath, const Path& newPath) {
    if (oldPath.empty() || newPath.empty()) {
        return;
    }

    bool replaced = false;
    std::vector<Path> updated;
    updated.reserve(recentDocuments_.size());
    for (const Path& path : recentDocuments_) {
        if (samePath(path, oldPath)) {
            if (!replaced) {
                updated.push_back(newPath);
                replaced = true;
            }
            continue;
        }
        if (!samePath(path, newPath)) {
            updated.push_back(path);
        }
    }

    if (!replaced) {
        updated.insert(updated.begin(), newPath);
    }
    if (updated.size() > 20) {
        updated.resize(20);
    }
    recentDocuments_ = std::move(updated);
    persistRecentDocuments();
}


void UIController::persistRecentDocuments() {
    if (metadataPath_.empty()) {
        return;
    }
    nlohmann::json json{{"version", 1}, {"recentDocuments", nlohmann::json::array()}};
    for (const auto& item : recentDocuments_) {
        json["recentDocuments"].push_back(utf8(item));
    }
    const auto text = json.dump(2);
    std::error_code error;
    std::filesystem::create_directories(metadataPath_.parent_path(), error);
    if (error) {
        metadataError_ = FileError{metadataPath_, FileStage::CreateDirectory, error, {}};
        return;
    }
    if (auto validation = detail::validateFileDestination(metadataPath_)) {
        metadataError_ = validation;
        return;
    }
    // Metadata failure is reported separately: it must not turn a successful CAD
    // save into a failed save or discard the user's in-memory document.
    metadataError_ = detail::replaceFile(metadataPath_, {reinterpret_cast<const uint8_t*>(text.data()), text.size()}).error;
}
}  // namespace app
