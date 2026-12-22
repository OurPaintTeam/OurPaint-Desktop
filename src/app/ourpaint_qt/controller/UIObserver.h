#ifndef OURPAINT_OURPAINTQT_UI_OBSERVER_H_
#define OURPAINT_OURPAINTQT_UI_OBSERVER_H_

#include <QString>
#include <QVector>

#include "../../editor/IUIObserver.h"
#include "Localization/LocalizationTypes.h"
#include "Widgets/NotificationSeverity.h"

namespace UI {
    enum class ActionId;
    enum class ConstraintType;
}

namespace QtApp {
    class QtUIController;

    // Forwards synchronous App notifications to the corresponding UI controller handlers.
    class UIObserver final : public app::IUIObserver {
    public:
        explicit UIObserver(QtUIController& controller) : controller_(controller) {}

        void updateDof(int dof);
        void setButtonsActive(const QVector<UI::ActionId>& buttons, bool active);
        void setButtonsVisible(const QVector<UI::ActionId>& buttons, bool visible);
        void setConstraintsVisible(const QVector<UI::ConstraintType>& constraints,
                                   bool visible);
        void setOnlyConstraintsVisible(const QVector<UI::ConstraintType>& constraints);

        void notifyUser(const QString& message, UI::NotificationSeverity severity);
        void notifyUser(UI::TextId textId, const QString& value,
                        UI::NotificationSeverity severity);

        void viewAboutToClose(app::ViewId view) override;
        void activeViewChanged(app::ViewId view) override;
        void toolChanged(app::ViewId view, ToolId tool) override;
        void redrawRequested(app::ViewId view) override;

    private:
        QtUIController& controller_;
    };
}
#endif // ! OURPAINT_OURPAINTQT_UI_OBSERVER_H_