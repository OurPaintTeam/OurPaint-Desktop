#ifndef OURPAINT_APP_PROJECTFILEASSOCIATIONMANAGER_H
#define OURPAINT_APP_PROJECTFILEASSOCIATIONMANAGER_H

#include <QObject>
#include <QPointer>

#include <functional>

namespace UI {
    class FileAssociationPanel;
}

namespace QtApp {
    class ProjectFileAssociationManager final : public QObject {
    public:
        explicit ProjectFileAssociationManager(QObject *parent = nullptr);
        void start(bool isDontAsked = false);
        void setDontAskAgainPreferenceWriter(std::function<bool(bool)> writer);

    private:
        void presentPrompt();

        bool isDontAsked_ = false;
        std::function<bool(bool)> preferenceWriter_;
        QPointer<UI::FileAssociationPanel> prompt_;
    };
}

#endif // OURPAINT_APP_PROJECTFILEASSOCIATIONMANAGER_H
