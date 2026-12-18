#ifndef OURPAINT_WASM
#ifndef OURPAINT_APP_QT_PROJECT_FILE_ASSOCIATION_MANAGER_H
#define OURPAINT_APP_QT_PROJECT_FILE_ASSOCIATION_MANAGER_H

#include <QObject>
#include <QPointer>

namespace UI {
class FileAssociationPanel;
}

namespace QtApp {
class ProjectFileAssociationManager final : public QObject {
    Q_OBJECT

public:
    explicit ProjectFileAssociationManager(QObject *parent = nullptr);
    void showPrompt();

signals:
    void choiceMade(bool registerAssociation, bool dontAskAgain);

private:
    void presentPrompt();

    QPointer<UI::FileAssociationPanel> prompt_;
};
}

#endif  // OURPAINT_APP_QT_PROJECT_FILE_ASSOCIATION_MANAGER_H
#endif