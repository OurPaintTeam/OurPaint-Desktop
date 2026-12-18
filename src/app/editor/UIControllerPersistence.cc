#include <algorithm>
#include <cstdint>
#include <limits>
#include <nlohmann/json.hpp>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>

EM_JS(void, downloadBrowserFile,
      (const char* name, const unsigned char* data, unsigned int length), {
    const contents = HEAPU8.slice(data, data + length);
    const blob = new Blob([contents], {type: 'application/octet-stream'});
    const url = URL.createObjectURL(blob);
    const link = document.createElement('a');
    link.href = url;
    link.download = UTF8ToString(name);
    link.style.display = 'none';
    document.body.appendChild(link);
    link.click();
    link.remove();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
});
#endif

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


#ifndef __EMSCRIPTEN__
FileError unsupportedDownload(const Path& path) {
    return {path, FileStage::Read,
            std::make_error_code(std::errc::operation_not_supported), std::nullopt};
}
#endif

#ifdef __EMSCRIPTEN__
struct ZipEntry {
    std::string fileName;
    core::persistence::DocumentBytes contents;
    std::uint32_t checksum = 0;
    std::uint32_t localHeaderOffset = 0;
};

void appendZip16(std::vector<std::uint8_t>& output, const std::uint16_t value) {
    output.push_back(static_cast<std::uint8_t>(value & 0xffu));
    output.push_back(static_cast<std::uint8_t>((value >> 8u) & 0xffu));
}

void appendZip32(std::vector<std::uint8_t>& output, const std::uint32_t value) {
    appendZip16(output, static_cast<std::uint16_t>(value & 0xffffu));
    appendZip16(output, static_cast<std::uint16_t>((value >> 16u) & 0xffffu));
}

std::uint32_t zipChecksum(const std::span<const std::uint8_t> bytes) {
    std::uint32_t checksum = 0xffffffffu;
    for (const std::uint8_t byte : bytes) {
        checksum ^= byte;
        for (int bit = 0; bit < 8; ++bit) {
            checksum = (checksum >> 1u) ^ (0xedb88320u & (0u - (checksum & 1u)));
        }
    }
    return ~checksum;
}

std::string documentDownloadName(const core::Document& document, const DocumentId id) {
    Path fileName = pathFromUtf8(document.name());
    if (!validDocumentFileName(fileName)) {
        fileName = pathFromUtf8("Document_" + std::to_string(id));
    }
    if (!documentExtension(fileName)) {
        fileName += ".ourp";
    }
    return utf8(fileName);
}

#endif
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


FileResult<bool> UIController::downloadDocument(Path path) {
    using Result = FileResult<bool>;
#ifdef __EMSCRIPTEN__
    if (path.empty() || !documentExtension(path.filename())) {
        return Result::failure(invalidPath(path));
    }
    auto bytes = detail::readFile(path);
    if (!bytes) {
        return Result::failure(bytes.error());
    }
    if (bytes.value().size() > std::numeric_limits<unsigned int>::max()) {
        return Result::failure(
            {path, FileStage::Read, std::make_error_code(std::errc::file_too_large), std::nullopt});
    }
    const std::string fileName = utf8(path.filename());
    downloadBrowserFile(fileName.c_str(),
                        reinterpret_cast<const unsigned char*>(bytes.value().data()),
                        static_cast<unsigned int>(bytes.value().size()));
    return Result::success(true);
#else
    return Result::failure(unsupportedDownload(path));
#endif
}

FileResult<bool> UIController::downloadDocument(const DocumentId documentId) {
    using Result = FileResult<bool>;
#ifdef __EMSCRIPTEN__
    const auto* document = manager_.at(documentId);
    if (document == nullptr) {
        return Result::failure(invalidPath(documentPath(documentId)));
    }
    auto encoded = core::persistence::encodeDocument(*document);
    if (!encoded) {
        return Result::failure(
            {documentPath(documentId), FileStage::Encode, {}, encoded.error()});
    }
    if (encoded.value().size() > std::numeric_limits<unsigned int>::max()) {
        return Result::failure({documentPath(documentId), FileStage::Encode,
                                std::make_error_code(std::errc::file_too_large), std::nullopt});
    }

    const std::string fileName = documentDownloadName(*document, documentId);
    downloadBrowserFile(fileName.c_str(),
                        reinterpret_cast<const unsigned char*>(encoded.value().data()),
                        static_cast<unsigned int>(encoded.value().size()));
    return Result::success(true);
#else
    return Result::failure(unsupportedDownload(documentPath(documentId)));
#endif
}

FileResult<bool> UIController::downloadDocuments(std::vector<DocumentId> documents) {
    using Result = FileResult<bool>;
#ifdef __EMSCRIPTEN__
    constexpr std::uint64_t MAX_ZIP_SIZE = std::numeric_limits<std::uint32_t>::max();
    constexpr std::size_t MAX_ZIP_ENTRIES = std::numeric_limits<std::uint16_t>::max();

    std::set<DocumentId> seenDocuments;
    std::set<std::string> seenNames;
    std::vector<ZipEntry> entries;
    entries.reserve((std::min)(documents.size(), MAX_ZIP_ENTRIES));
    std::uint64_t estimatedSize = 22;

    for (const DocumentId documentId : documents) {
        if (!seenDocuments.insert(documentId).second) {
            continue;
        }
        if (entries.size() == MAX_ZIP_ENTRIES) {
            return Result::failure(
                {{}, FileStage::Encode, std::make_error_code(std::errc::file_too_large), std::nullopt});
        }

        const auto* document = manager_.at(documentId);
        if (document == nullptr) {
            return Result::failure(invalidPath(documentPath(documentId)));
        }
        auto encoded = core::persistence::encodeDocument(*document);
        if (!encoded) {
            return Result::failure(
                {documentPath(documentId), FileStage::Encode, {}, encoded.error()});
        }

        std::string fileName = documentDownloadName(*document, documentId);
        if (!seenNames.insert(fileName).second) {
            const Path path = pathFromUtf8(fileName);
            const std::string stem = utf8(path.stem());
            const std::string extension = utf8(path.extension());
            std::string candidate;
            unsigned int suffix = 1;
            do {
                candidate = stem + "_" + std::to_string(documentId);
                if (suffix > 1) {
                    candidate += "_" + std::to_string(suffix);
                }
                candidate += extension;
                ++suffix;
            } while (!seenNames.insert(candidate).second);
            fileName = std::move(candidate);
        }
        if (fileName.size() > std::numeric_limits<std::uint16_t>::max() ||
            encoded.value().size() > std::numeric_limits<std::uint32_t>::max()) {
            return Result::failure(
                {documentPath(documentId), FileStage::Encode,
                 std::make_error_code(std::errc::file_too_large), std::nullopt});
        }

        estimatedSize += 30u + fileName.size() + encoded.value().size() + 46u + fileName.size();
        if (estimatedSize > MAX_ZIP_SIZE) {
            return Result::failure(
                {{}, FileStage::Encode, std::make_error_code(std::errc::file_too_large), std::nullopt});
        }

        ZipEntry entry;
        entry.fileName = std::move(fileName);
        entry.checksum = zipChecksum(std::span<const std::uint8_t>(encoded.value()));
        entry.contents = std::move(encoded.value());
        entries.push_back(std::move(entry));
    }

    if (entries.empty()) {
        return Result::success(false);
    }

    std::vector<std::uint8_t> archive;
    archive.reserve(static_cast<std::size_t>(estimatedSize));
    for (ZipEntry& entry : entries) {
        entry.localHeaderOffset = static_cast<std::uint32_t>(archive.size());
        appendZip32(archive, 0x04034b50u);
        appendZip16(archive, 20);
        appendZip16(archive, 0x0800u);
        appendZip16(archive, 0);
        appendZip16(archive, 0);
        appendZip16(archive, 0);
        appendZip32(archive, entry.checksum);
        appendZip32(archive, static_cast<std::uint32_t>(entry.contents.size()));
        appendZip32(archive, static_cast<std::uint32_t>(entry.contents.size()));
        appendZip16(archive, static_cast<std::uint16_t>(entry.fileName.size()));
        appendZip16(archive, 0);
        archive.insert(archive.end(), entry.fileName.begin(), entry.fileName.end());
        archive.insert(archive.end(), entry.contents.begin(), entry.contents.end());
    }

    const std::uint32_t centralDirectoryOffset = static_cast<std::uint32_t>(archive.size());
    for (const ZipEntry& entry : entries) {
        appendZip32(archive, 0x02014b50u);
        appendZip16(archive, 20);
        appendZip16(archive, 20);
        appendZip16(archive, 0x0800u);
        appendZip16(archive, 0);
        appendZip16(archive, 0);
        appendZip16(archive, 0);
        appendZip32(archive, entry.checksum);
        appendZip32(archive, static_cast<std::uint32_t>(entry.contents.size()));
        appendZip32(archive, static_cast<std::uint32_t>(entry.contents.size()));
        appendZip16(archive, static_cast<std::uint16_t>(entry.fileName.size()));
        appendZip16(archive, 0);
        appendZip16(archive, 0);
        appendZip16(archive, 0);
        appendZip16(archive, 0);
        appendZip32(archive, 0);
        appendZip32(archive, entry.localHeaderOffset);
        archive.insert(archive.end(), entry.fileName.begin(), entry.fileName.end());
    }

    const std::uint32_t centralDirectorySize =
        static_cast<std::uint32_t>(archive.size()) - centralDirectoryOffset;
    appendZip32(archive, 0x06054b50u);
    appendZip16(archive, 0);
    appendZip16(archive, 0);
    appendZip16(archive, static_cast<std::uint16_t>(entries.size()));
    appendZip16(archive, static_cast<std::uint16_t>(entries.size()));
    appendZip32(archive, centralDirectorySize);
    appendZip32(archive, centralDirectoryOffset);
    appendZip16(archive, 0);

    constexpr char ARCHIVE_NAME[] = "OurPaintDocuments.zip";
    downloadBrowserFile(ARCHIVE_NAME, archive.data(), static_cast<unsigned int>(archive.size()));
    return Result::success(true);
#else
    static_cast<void>(documents);
    return Result::failure(unsupportedDownload({}));
#endif
}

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
