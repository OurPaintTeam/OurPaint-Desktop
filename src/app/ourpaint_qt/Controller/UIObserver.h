#ifndef OURPAINT_OURPAINTQT_UI_OBSERVER_H_
#define OURPAINT_OURPAINTQT_UI_OBSERVER_H_

#include "../../editor/IUIObserver.h"
#include "Application/UIManager.h"

namespace QtApp {
    // Translates synchronous App notifications to Qt signals on the GUI thread.
    // viewClosing must be delivered directly while findViewport(view) is still valid.
    class UIObserver final : public QObject, public app::IUIObserver {
        Q_OBJECT
    public:
        void viewAboutToClose(const app::ViewId view) override {
            emit viewClosing(view);
        }
        void activeViewChanged(const app::ViewId view) override {
            emit activeChanged(view);
        }
        void toolChanged(const app::ViewId view, const ToolId tool) override {
            emit selectedToolChanged(view, tool);
        }
        void redrawRequested(const app::ViewId view) override {
            emit redraw(view);
        }

        signals:
            void viewClosing(app::ViewId view);
            void activeChanged(app::ViewId view);
            void selectedToolChanged(app::ViewId view, ToolId tool);
            void redraw(app::ViewId view);
    };
}
#endif // ! OURPAINT_OURPAINTQT_UI_OBSERVER_H_