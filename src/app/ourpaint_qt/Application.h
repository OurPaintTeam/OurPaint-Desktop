#ifndef OURPAINT_OURPAINT_QT_UI_QT_APPLICATION_H_
#define OURPAINT_OURPAINT_QT_UI_QT_APPLICATION_H_

#include <QApplication>
#include <QLocalServer>
#include <QStringList>

#include <memory>

#include <Diagnostics/ApplicationLogger.h>
#include "FileAssociation/ProjectFileAssociationManager.h"
#include "Controller/QtUIController.h"
#include "UIController.h"

namespace QtApp {
    class Application {
    public:
        Application(int& argc, char** argv);
        ~Application();
        int exec() const;

    private:
        bool setupSingleInstance(const QStringList& paths);
        static bool trySendToRunningInstance(const QStringList& paths);

        QApplication QT_;
        UI::ApplicationLogger LOGGER_;
        app::UIController APP_CONTROLLER_;
        QtUIController QT_UI_CONTROLLER_;
        ProjectFileAssociationManager ASSOCIATION_MANAGER_;
        std::unique_ptr<QLocalServer> SERVER_;
        bool SECONDARY_{false};
    };
}

#endif  // OURPAINT_OURPAINT_QT_UI_QT_APPLICATION_H_
