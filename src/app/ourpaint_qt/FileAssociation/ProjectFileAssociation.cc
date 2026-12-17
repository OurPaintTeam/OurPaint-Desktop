#include "ProjectFileAssociation.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QStringList>

#if defined(Q_OS_WIN)
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#endif

namespace {
#if defined(Q_OS_WIN) || defined(Q_OS_LINUX)
    const QString PROJECT_EXTENSION = QStringLiteral(".ourp");

    QString applicationPath() {
        const QFileInfo application(QCoreApplication::applicationFilePath());
        const QString canonicalPath = application.canonicalFilePath();
        return canonicalPath.isEmpty() ? application.absoluteFilePath() : canonicalPath;
    }
#endif

#if defined(Q_OS_WIN)
    const QString PROJECT_PROG_ID = QStringLiteral("OurPaint.Project");

    QString registryOpenCommand() {
        return QStringLiteral("\"%1\" \"%2\"")
            .arg(QDir::toNativeSeparators(applicationPath()), QStringLiteral("%1"));
    }

    bool isWindowsAssociationRegistered() {
        QSettings registry(QStringLiteral("HKEY_CURRENT_USER\\Software\\Classes"), QSettings::NativeFormat);
        const QString registeredType = registry.value(PROJECT_EXTENSION + QStringLiteral("/.")).toString();
        const QString registeredCommand = registry.value(PROJECT_PROG_ID + QStringLiteral("/shell/open/command/."))
                                              .toString();
        return registeredType == PROJECT_PROG_ID &&
               registeredCommand.compare(registryOpenCommand(), Qt::CaseInsensitive) == 0;
    }

    bool registerWindowsAssociation() {
        QSettings registry(QStringLiteral("HKEY_CURRENT_USER\\Software\\Classes"), QSettings::NativeFormat);
        const QString appPath = QDir::toNativeSeparators(applicationPath());
        registry.setValue(PROJECT_EXTENSION + QStringLiteral("/."), PROJECT_PROG_ID);
        registry.setValue(PROJECT_PROG_ID + QStringLiteral("/."), QStringLiteral("OurPaint Project File"));
        registry.setValue(PROJECT_PROG_ID + QStringLiteral("/DefaultIcon/."), appPath + QStringLiteral(",0"));
        registry.setValue(PROJECT_PROG_ID + QStringLiteral("/shell/open/command/."), registryOpenCommand());
        registry.sync();
        if (registry.status() != QSettings::NoError) {
            return false;
        }

        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
        return isWindowsAssociationRegistered();
    }
#elif defined(Q_OS_LINUX)
    const QString PROJECT_MIME_TYPE = QStringLiteral("application/x-ourp-project");
    const QString DESKTOP_FILE_NAME = QStringLiteral("OurPaint.desktop");
    const QString PROJECT_MIME_ICON = QStringLiteral("application-x-ourp-project");
    constexpr int PROCESS_START_TIMEOUT_MS = 2000;
    constexpr int PROCESS_FINISH_TIMEOUT_MS = 5000;

    QString desktopExecCommand() {
        QString path = applicationPath();
        path.replace(QStringLiteral("\\"), QStringLiteral("\\\\"));
        path.replace(QStringLiteral("\""), QStringLiteral("\\\""));
        path.replace(QStringLiteral("`"), QStringLiteral("\\`"));
        path.replace(QStringLiteral("$"), QStringLiteral("\\$"));
        path.replace(QLatin1Char('%'), QStringLiteral("%%"));
        return QStringLiteral("\"%1\" %f").arg(path);
    }

    bool runDesktopTool(const QString& executable, const QStringList& arguments,
                        QString *standardOutput = nullptr) {
        const QString program = QStandardPaths::findExecutable(executable);
        if (program.isEmpty()) {
            return false;
        }
        QProcess process;
        process.start(program, arguments);
        if (!process.waitForStarted(PROCESS_START_TIMEOUT_MS) ||
            !process.waitForFinished(PROCESS_FINISH_TIMEOUT_MS) ||
            process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
            return false;
        }
        if (standardOutput) {
            *standardOutput = QString::fromLocal8Bit(process.readAllStandardOutput()).trimmed();
        }
        return true;
    }

    bool writeFile(const QString& path, const QByteArray& contents) {
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size()) {
            return false;
        }
        return file.commit();
    }

    bool desktopFileMatchesApplication(const QString& path) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            return false;
        }
        const QByteArray expected = QStringLiteral("Exec=")
                                       .append(desktopExecCommand())
                                       .toUtf8();
        while (!file.atEnd()) {
            if (file.readLine().trimmed() == expected) {
                return true;
            }
        }
        return false;
    }

    bool isLinuxAssociationRegistered() {
        QString desktopId;
        if (!runDesktopTool(QStringLiteral("xdg-mime"),
                            {QStringLiteral("query"), QStringLiteral("default"), PROJECT_MIME_TYPE},
                            &desktopId) || desktopId.isEmpty() || QFileInfo(desktopId).fileName() != desktopId) {
            return false;
        }
        const QString relativePath = QStringLiteral("applications/") + desktopId;
        const QStringList dataLocations = QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
        for (const QString& location : dataLocations) {
            if (desktopFileMatchesApplication(QDir(location).filePath(relativePath))) {
                return true;
            }
        }
        return false;
    }

    bool registerLinuxAssociation() {
        const QString dataDirectory = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
        if (dataDirectory.isEmpty()) {
            return false;
        }
        const QDir dataDir(dataDirectory);
        const QString applicationsPath = dataDir.filePath(QStringLiteral("applications"));
        const QString mimeDirectory = dataDir.filePath(QStringLiteral("mime"));
        const QString mimePackagesPath = QDir(mimeDirectory).filePath(QStringLiteral("packages"));
        const QString iconDirectory = dataDir.filePath(QStringLiteral("icons/hicolor/scalable/apps"));
        const QString projectIconDirectory = dataDir.filePath(QStringLiteral("icons/hicolor/scalable/mimetypes"));
        if (!QDir().mkpath(applicationsPath) || !QDir().mkpath(mimePackagesPath) ||
            !QDir().mkpath(iconDirectory) || !QDir().mkpath(projectIconDirectory)) {
            return false;
        }

        const QString desktopEntry = QStringLiteral(
            "[Desktop Entry]\n"
            "Type=Application\n"
            "Name=OurPaint\n"
            "Exec=%1\n"
            "Icon=ourpaint\n"
            "Terminal=false\n"
            "Categories=Graphics;\n"
            "MimeType=%2;\n")
                                        .arg(desktopExecCommand(), PROJECT_MIME_TYPE);
        const QByteArray mimeDefinition = QStringLiteral(
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<mime-info xmlns=\"http://www.freedesktop.org/standards/shared-mime-info\">\n"
            "  <mime-type type=\"%1\">\n"
            "    <comment>OurPaint project</comment>\n"
            "    <icon name=\"%2\"/>\n"
            "    <glob pattern=\"*%3\"/>\n"
            "  </mime-type>\n"
            "</mime-info>\n")
                                           .arg(PROJECT_MIME_TYPE, PROJECT_MIME_ICON, PROJECT_EXTENSION)
                                           .toUtf8();
        QFile bundledIcon(QStringLiteral(":/OurPaint/Icons/Logo/Logo.svg"));
        if (!bundledIcon.open(QIODevice::ReadOnly)) {
            return false;
        }
        const QByteArray iconContents = bundledIcon.readAll();
        if (!writeFile(QDir(applicationsPath).filePath(DESKTOP_FILE_NAME), desktopEntry.toUtf8()) ||
            !writeFile(QDir(mimePackagesPath).filePath(QStringLiteral("ourpaint.xml")), mimeDefinition) ||
            !writeFile(QDir(iconDirectory).filePath(QStringLiteral("ourpaint.svg")), iconContents) ||
            !writeFile(QDir(projectIconDirectory).filePath(PROJECT_MIME_ICON + QStringLiteral(".svg")), iconContents)) {
            return false;
        }

        return runDesktopTool(QStringLiteral("update-mime-database"), {mimeDirectory}) &&
               runDesktopTool(QStringLiteral("xdg-mime"),
                              {QStringLiteral("default"), DESKTOP_FILE_NAME, PROJECT_MIME_TYPE}) &&
               isLinuxAssociationRegistered();
    }
#endif
}

bool QtApp::ProjectFileAssociation::isSupported() {
#if defined(Q_OS_WIN) || defined(Q_OS_LINUX)
    return true;
#else
    return false;
#endif
}

bool QtApp::ProjectFileAssociation::isRegistered() {
#if defined(Q_OS_WIN)
    return isWindowsAssociationRegistered();
#elif defined(Q_OS_LINUX)
    return isLinuxAssociationRegistered();
#else
    return false;
#endif
}

bool QtApp::ProjectFileAssociation::registerApplication() {
#if defined(Q_OS_WIN)
    return registerWindowsAssociation();
#elif defined(Q_OS_LINUX)
    return registerLinuxAssociation();
#else
    return false;
#endif
}
