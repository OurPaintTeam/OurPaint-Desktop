#include "QtUIControllerPrivate.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QSet>
#include <QStandardPaths>

#include <algorithm>
#include <filesystem>
#include <string>

#include "Diagnostics/ApplicationLogger.h"
#include "Localization/TranslationManager.h"
#include "Viewport/QtViewport.h"

using namespace QtApp::Private;
void QtApp::QtUIController::updateDocumentPath(
    const UI::DocumentID documentId, const std::filesystem::path& path) {
    const app::ViewId view = static_cast<app::ViewId>(documentId);
    const app::DocumentId appDocumentId = controller_.documentOf(view);
    if (appDocumentId == app::InvalidDocumentId) {
        return;
    }

    const QString pathText = pathToQString(path);
    const QString name = QString::fromStdString(controller_.documentName(appDocumentId));
    for (UI::DocumentInfo& document : documents_) {
        const app::ViewId documentView = static_cast<app::ViewId>(document.id);
        if (controller_.documentOf(documentView) == appDocumentId) {
            document.name = name;
            document.path = pathText;
            uiManager_.updateDocumentTabInfo(document);
        }
    }

    startPageDocumentInfos();
    uiManager_.setStartPageDocuments(recentDocumentInfos_);
}

QString QtApp::QtUIController::initialSavePath(const UI::DocumentInfo& document) const {
    QString directory = pathToQString(controller_.getSettings().defaultProjectsDirectory());
    if (directory.isEmpty()) {
        directory = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    }
    if (directory.isEmpty()) {
        directory = QDir::homePath();
    }
    return QDir(directory).filePath(document.name + QStringLiteral(".ourp"));
}

QVector<UI::DocumentInfo>::iterator QtApp::QtUIController::findDocument(
    const UI::DocumentID documentId) {
    return std::find_if(documents_.begin(), documents_.end(),
                        [documentId](const UI::DocumentInfo& document) {
                            return document.id == documentId;
                        });
}

QVector<UI::DocumentInfo>::const_iterator QtApp::QtUIController::findDocument(
    const UI::DocumentID documentId) const {
    return std::find_if(documents_.cbegin(), documents_.cend(),
                        [documentId](const UI::DocumentInfo& document) {
                            return document.id == documentId;
                        });
}

bool QtApp::QtUIController::isDocumentModified(const UI::DocumentID documentId) const {
    if (!isOpen(documentId)) {
        return false;
    }

    const app::ViewId view = static_cast<app::ViewId>(documentId);
    const app::DocumentId appDocumentId = controller_.documentOf(view);
    return appDocumentId != app::InvalidDocumentId &&
           controller_.documentModified(appDocumentId);
}

void QtApp::QtUIController::startPageDocumentInfos() {
    const auto& recentDocuments = controller_.recentDocuments();
    QVector<UI::DocumentFileInfo> fileInfos;
    fileInfos.reserve(static_cast<qsizetype>(recentDocuments.size()));

    for (const std::filesystem::path& path : recentDocuments) {
        if (path.empty()) {
            continue;
        }

        UI::DocumentFileInfo info;
        info.path = pathToQString(path);
        if (info.path.isEmpty()) {
            continue;
        }
        info.name = QFileInfo(info.path).fileName();

        const app::DocumentId appDocumentId = controller_.findOpenDocument(path);
        if (appDocumentId != app::InvalidDocumentId) {
            info.name = QString::fromStdString(controller_.documentName(appDocumentId));
        }
        fileInfos.push_back(info);
    }
    recentDocumentInfos_ = fileInfos;
}
void QtApp::QtUIController::openDocumentFile(const QString& path) {
    if (path.trimmed().isEmpty()) {
        return;
    }

    const auto result = controller_.openDocument(pathFromQString(path));
    if (!result) {
        notifyUser(QCoreApplication::translate(
                      "QtUIController", "The document could not be opened."),
                   UI::NotificationSeverity::Error);
        return;
    }

    const app::DocumentId appDocumentId = result.value();
    for (const UI::DocumentInfo& document : documents_) {
        const app::ViewId view = static_cast<app::ViewId>(document.id);
        if (controller_.documentOf(view) != appDocumentId) {
            continue;
        }

        if (lightWindowViews_.contains(view)) {
            returnDocumentToMain(document.id);
            return;
        }

        uiManager_.showDocument(document);
        app::ViewportController* const viewport = controller_.findViewport(view);
        if (viewport != nullptr && mainRenderer_) {
            controller_.setActiveDocumentView(view);
            mainRenderer_->showViewport(viewport);
        }
        return;
    }

    const app::ViewId view = controller_.createDocumentView(appDocumentId);
    if (view == app::InvalidViewId) {
        controller_.closeDocument(appDocumentId);
        notifyUser(QCoreApplication::translate(
                      "QtUIController", "The document could not be opened."),
                   UI::NotificationSeverity::Error);
        return;
    }

    const QString name = QString::fromStdString(controller_.documentName(appDocumentId));
    attach(view);
    notifyUser(UI::TextId::NotificationDocumentOpened, name,
               UI::NotificationSeverity::Info);
}

void QtApp::QtUIController::renameOpenDocument(
    const UI::DocumentID documentId, const QString& requestedName) {
    const app::ViewId view = static_cast<app::ViewId>(documentId);
    const app::DocumentId appDocumentId = controller_.documentOf(view);
    if (appDocumentId == app::InvalidDocumentId || !isOpen(documentId)) {
        return;
    }

    const QString currentName = QString::fromStdString(controller_.documentName(appDocumentId));
    const QByteArray utf8Name = requestedName.toUtf8();
    const std::string appName(utf8Name.constData(), static_cast<std::size_t>(utf8Name.size()));
    if (!controller_.renameDocument(appDocumentId, appName)) {
        renameDocumentTab(documentId, currentName);
        notifyUser(UI::TextId::InvalidDocumentName, {}, UI::NotificationSeverity::Error);
        return;
    }

    for (UI::DocumentInfo& document : documents_) {
        const app::ViewId documentView = static_cast<app::ViewId>(document.id);
        if (controller_.documentOf(documentView) == appDocumentId) {
            document.name = requestedName;
            renameDocumentTab(document.id, requestedName);
        }
    }
    notifyUser(UI::TextId::NotificationDocumentRenamed, requestedName,
               UI::NotificationSeverity::Info);
}

void QtApp::QtUIController::renameRecentDocument(
    const QString& documentPath, const QString& requestedName) {
    const auto recent = std::find_if(
        recentDocumentInfos_.cbegin(), recentDocumentInfos_.cend(),
        [&documentPath](const UI::DocumentFileInfo& info) {
            return info.path == documentPath;
        });
    if (recent == recentDocumentInfos_.cend()) {
        return;
    }

    const QString currentName = recent->name;
    const QString submittedName = requestedName.trimmed();
    if (submittedName == currentName) {
        return;
    }

    const std::filesystem::path sourcePath = pathFromQString(documentPath);
    if (sourcePath.empty()) {
        uiManager_.renameStartPageDocument(documentPath, currentName);
        return;
    }

    const app::DocumentId openDocumentId = controller_.findOpenDocument(sourcePath);
    if (openDocumentId != app::InvalidDocumentId) {
        for (const UI::DocumentInfo& document : documents_) {
            const app::ViewId view = static_cast<app::ViewId>(document.id);
            if (controller_.documentOf(view) == openDocumentId) {
                renameOpenDocument(document.id, requestedName);
                handleStartPageShown();
                return;
            }
        }

        const QByteArray utf8Name = requestedName.toUtf8();
        const std::string appName(utf8Name.constData(),
                                  static_cast<std::size_t>(utf8Name.size()));
        if (!controller_.renameDocument(openDocumentId, appName)) {
            notifyUser(UI::TextId::InvalidDocumentName, {},
                       UI::NotificationSeverity::Error);
            return;
        }
        handleStartPageShown();
        notifyUser(UI::TextId::NotificationDocumentRenamed, requestedName,
                   UI::NotificationSeverity::Info);
        return;
    }

    const QByteArray utf8Name = submittedName.toUtf8();
    const std::string appName(utf8Name.constData(),
                              static_cast<std::size_t>(utf8Name.size()));
    const auto renameResult = controller_.renameRecentDocumentFile(sourcePath, appName);
    if (!renameResult) {
        const app::FileError& error = renameResult.error();
        uiManager_.renameStartPageDocument(documentPath, currentName);
        if (error.systemError == std::errc::file_exists ||
            error.systemError == std::errc::invalid_argument) {
            notifyUser(UI::TextId::InvalidDocumentName, {},
                       UI::NotificationSeverity::Error);
        } else {
            notifyUser(QCoreApplication::translate(
                           "QtUIController", "The document could not be renamed."),
                       UI::NotificationSeverity::Error);
        }
        return;
    }
    if (!renameResult.value()) {
        uiManager_.renameStartPageDocument(documentPath, currentName);
        return;
    }

    handleStartPageShown();
    notifyUser(UI::TextId::NotificationDocumentRenamed, submittedName,
               UI::NotificationSeverity::Info);
}
void QtApp::QtUIController::deleteRecentDocument(const QString& documentPath) {
    const auto recent = std::find_if(
        recentDocumentInfos_.cbegin(), recentDocumentInfos_.cend(),
        [&documentPath](const UI::DocumentFileInfo& info) {
            return info.path == documentPath;
        });
    if (recent == recentDocumentInfos_.cend()) {
        return;
    }

    const std::filesystem::path path = pathFromQString(documentPath);
    if (path.empty()) {
        return;
    }

    const QString name = recent->name;
    const app::DocumentId appDocumentId = controller_.findOpenDocument(path);
    if (appDocumentId != app::InvalidDocumentId) {
        closeOpenDocument(appDocumentId);
    }

    if (controller_.deleteDocumentFile(path)) {
        notifyUser(QCoreApplication::translate(
                       "QtUIController", "The document could not be deleted."),
                   UI::NotificationSeverity::Error);
        handleStartPageShown();
        return;
    }

    handleStartPageShown();
    notifyUser(UI::TextId::NotificationDocumentRemoved, name,
               UI::NotificationSeverity::Info);
}

void QtApp::QtUIController::deleteDocument(const UI::DocumentID documentId) {
    const app::ViewId view = static_cast<app::ViewId>(documentId);
    const app::DocumentId appDocumentId = controller_.documentOf(view);
    if (appDocumentId == app::InvalidDocumentId) {
        return;
    }

    const std::filesystem::path path = controller_.documentPath(appDocumentId);
    const QString name = QString::fromStdString(controller_.documentName(appDocumentId));
    closeOpenDocument(appDocumentId);

    if (!path.empty() && controller_.deleteDocumentFile(path)) {
        notifyUser(QCoreApplication::translate(
                       "QtUIController", "The document could not be deleted."),
                   UI::NotificationSeverity::Error);
        if (startPageVisible_) {
            handleStartPageShown();
        }
        return;
    }

    if (startPageVisible_) {
        handleStartPageShown();
    }
    notifyUser(UI::TextId::NotificationDocumentRemoved, name,
               UI::NotificationSeverity::Info);
}
void QtApp::QtUIController::createNewDocument(const QString& requestedName) {
    QString name = requestedName.trimmed();
    if (name.isEmpty()) {
        name = QStringLiteral("Untitled-%1").arg(++nameIndex);
    }

    const app::DocumentId documentId = controller_.createDocument(name.toStdString());
    if (documentId == app::InvalidDocumentId) {
        return;
    }

    const app::ViewId view = controller_.createDocumentView(documentId);
    if (view == app::InvalidViewId) {
        controller_.closeDocument(documentId);
        return;
    }

    attach(view);
    notifyUser(UI::TextId::NotificationDocumentCreated, name, UI::NotificationSeverity::Info);
}