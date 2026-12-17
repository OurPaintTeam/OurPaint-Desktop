#include "Application.h"
#include "ApplicationPaths.h"

#include <QAbstractSocket>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDataStream>
#include <QDir>
#include <QFileInfo>
#include <QIcon>
#include <QLocalSocket>
#include <QTimer>

namespace {
constexpr auto SINGLE_INSTANCE_SERVER_NAME = "OurPaintSingleInstance";
constexpr auto SOCKET_CONNECT_TIMEOUT_MS   = 500;
constexpr auto SOCKET_WRITE_TIMEOUT_MS     = 500;
}

QtApp::Application::Application(int& argc, char** argv)
    : QT_(argc, argv),
      QT_UI_CONTROLLER_(APP_CONTROLLER_) {

    QT_.setOrganizationName(QString::fromLatin1(app::ApplicationPaths::organizationName()));
    QT_.setApplicationName(QString::fromLatin1(app::ApplicationPaths::applicationName()));

    if (!LOGGER_.install()) {
        qWarning("Application log file could not be opened.");
    }
    UI::ApplicationLogger::write(UI::LogLevel::Info,
                                 UI::LogCategory::Startup,
                                 nullptr,
                                 QStringLiteral("Application startup"));

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addPositionalArgument(QStringLiteral("files"),
                                 QStringLiteral("Paths to .ourp documents."),
                                 QStringLiteral("[files...]"));
    parser.process(QT_);

    QStringList paths;
    for (const QString& path : parser.positionalArguments()) {
        paths.push_back(QFileInfo(path).absoluteFilePath());
    }
    if (!setupSingleInstance(paths)) {
        SECONDARY_ = true;
        return;
    }

    if (APP_CONTROLLER_.start()) {
        UI::ApplicationLogger::write(
            UI::LogLevel::Warning, UI::LogCategory::Startup, nullptr,
            QStringLiteral("Recent-document metadata could not be loaded"));
    }
    if (!QDir::setCurrent(QCoreApplication::applicationDirPath())) {
        qWarning("Could not select the application resource directory.");
    }

    QT_.setWindowIcon(QIcon(QStringLiteral(":/OurPaint/Icons/Logo/Logo.svg")));
    ASSOCIATION_MANAGER_.setDontAskAgainPreferenceWriter([this](const bool dontAskAgain) {
        auto& settings = APP_CONTROLLER_.getSettings();
        settings.setDontAskAgainForProjectAssociation(dontAskAgain);
        return settings.save();
    });

    QT_UI_CONTROLLER_.start();
    QT_UI_CONTROLLER_.openFilesFromCommandLine(paths);
    ASSOCIATION_MANAGER_.start(
        APP_CONTROLLER_.getSettings().dontAskAgainForProjectAssociation());
}

QtApp::Application::~Application() {
    SERVER_.reset();
}

bool QtApp::Application::trySendToRunningInstance(const QStringList& paths) {
    QLocalSocket socket;
    socket.connectToServer(QString::fromLatin1(SINGLE_INSTANCE_SERVER_NAME));
    if (!socket.waitForConnected(SOCKET_CONNECT_TIMEOUT_MS)) {
        return false;
    }

    QDataStream stream(&socket);
    stream << paths;
    socket.flush();
    return socket.bytesToWrite() == 0 || socket.waitForBytesWritten(SOCKET_WRITE_TIMEOUT_MS);
}

bool QtApp::Application::setupSingleInstance(const QStringList& paths) {
    if (trySendToRunningInstance(paths)) {
        return false;
    }

    SERVER_ = std::make_unique<QLocalServer>();
    SERVER_->setSocketOptions(QLocalServer::UserAccessOption);
    if (!SERVER_->listen(QString::fromLatin1(SINGLE_INSTANCE_SERVER_NAME))) {
        if (trySendToRunningInstance(paths)) {
            return false;
        }
        if (SERVER_->serverError() == QAbstractSocket::AddressInUseError) {
            QLocalServer::removeServer(QString::fromLatin1(SINGLE_INSTANCE_SERVER_NAME));
            SERVER_->listen(QString::fromLatin1(SINGLE_INSTANCE_SERVER_NAME));
        }
        if (!SERVER_->isListening()) {
            qWarning() << "Single-instance listener unavailable:" << SERVER_->errorString();
        }
    }

    QObject::connect(SERVER_.get(), &QLocalServer::newConnection, SERVER_.get(), [this] {
        while (QLocalSocket* const socket = SERVER_->nextPendingConnection()) {
            const auto read = [this, socket] {
                QDataStream stream(socket);
                stream.startTransaction();
                QStringList received;
                stream >> received;
                if (!stream.commitTransaction()) {
                    return;
                }
                QT_UI_CONTROLLER_.openFilesFromCommandLine(received);
                socket->disconnectFromServer();
                socket->deleteLater();
            };
            QObject::connect(socket, &QLocalSocket::readyRead, socket, read);
            QObject::connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
            if (socket->bytesAvailable() > 0) {
                QTimer::singleShot(0, socket, read);
            }
        }
    });
    return true;
}

int QtApp::Application::exec() const {
    return SECONDARY_ ? 0 : QT_.exec();
}
