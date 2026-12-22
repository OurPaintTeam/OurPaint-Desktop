#ifndef OURPAINT_OURPAINTQT_UI_OBSERVER_H_
#define OURPAINT_OURPAINTQT_UI_OBSERVER_H_

#include <QDataStream>

#include "../../editor/IUIObserver.h"
#include "Application/UIManager.h"

namespace app {
    // Keep these overloads: Qt's generated meta-object code instantiates
    // QDataStream operators for ViewId, even if we never serialize it ourselves.
    // On Linux x86-64, std::uint64_t is unsigned long, but Qt's quint64 is
    // unsigned long long. Streaming through quint64 avoids a compile error.
    // Keep both overloads in namespace app so Qt can find them via ADL.

    inline QDataStream& operator<<(QDataStream& out,
                                   app::ViewId  v) {
        return out << static_cast<quint64>(v);
    }

    inline QDataStream& operator>>(QDataStream& in,
                                   app::ViewId& v) {
        quint64 tmp = 0;
        in >> tmp;
        v = static_cast<app::ViewId>(tmp);
        return in;
    }
}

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