#ifndef OURPAINT_OURPAINT_QT_UI_QT_VIEWPORT_H_
#define OURPAINT_OURPAINT_QT_UI_QT_VIEWPORT_H_

#ifdef OURPAINT_WASM
#include <QOpenGLWindow>
#include <glad/gl.h>  // Let Qt include GLES declarations before GLAD defines function macros.
#else
#include <glad/gl.h>  // Must precede Qt OpenGL headers.
#include <QOpenGLWindow>
#endif

#include <functional>
#include <set>
#include <QTimer>

namespace app {
class ViewportController;
}

namespace QtApp {
    class QtViewport final : public QOpenGLWindow {
    public:
        QtViewport();
        ~QtViewport() override;
        void showViewport(app::ViewportController* controller);
        void releaseViewport(app::ViewportController* controller);
        void releaseAll();
        std::function<void()> activated;
        std::function<void()> mouseStopped;

    protected:
        void initializeGL() override;
        void paintGL() override;
        void mouseMoveEvent(QMouseEvent* event) override;
        void mousePressEvent(QMouseEvent* event) override;
        void mouseReleaseEvent(QMouseEvent* event) override;
        void wheelEvent(QWheelEvent* event) override;
        void keyPressEvent(QKeyEvent* event) override;
        void keyReleaseEvent(QKeyEvent* event) override;
        void focusInEvent(QFocusEvent* event) override;
        bool event(QEvent* event) override;

    private:
        void mouseButton(QMouseEvent* event, bool pressed);
        void key(QKeyEvent* event, bool pressed);
        app::ViewportController* current_ = nullptr;
        // Inactive tabs can still own GPU objects in this context.
        std::set<app::ViewportController*> residents_;
        bool glReady_ = false;
        QTimer* mouseStopTimer_ = nullptr;
    };
}
#endif //OURPAINT_OURPAINT_QT_UI_QT_VIEWPORT_H_
