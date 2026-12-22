#ifndef OURPAINT_OURPAINT_QT_UI_QT_APPLICATION_H_
#define OURPAINT_OURPAINT_QT_UI_QT_APPLICATION_H_

#include <QApplication>

#ifndef OURPAINT_WASM
#include <QLocalServer>
#include <QStringList>

#include <memory>
#endif

#include <Diagnostics/ApplicationLogger.h>
#include "controller/QtUIController.h"
#include "UIController.h"

namespace QtApp {
    class Application {
    public:
        Application(int& argc, char** argv);
        ~Application();
        int exec() const;

    private:
#ifndef OURPAINT_WASM
        bool setupSingleInstance(const QStringList& paths);
        static bool trySendToRunningInstance(const QStringList& paths);
#endif

        QApplication QT_;
        UI::ApplicationLogger LOGGER_;
        app::UIController APP_CONTROLLER_;
        QtApp::QtUIController QT_UI_CONTROLLER_;
#ifndef OURPAINT_WASM
        std::unique_ptr<QLocalServer> SERVER_;
        bool SECONDARY_{false};
#endif
    };
}

#endif  // OURPAINT_OURPAINT_QT_UI_QT_APPLICATION_H_
