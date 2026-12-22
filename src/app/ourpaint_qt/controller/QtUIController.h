#ifndef OURPAINT_OURPAINT_QT_UI_QT_CONTROLLER_H_
#define OURPAINT_OURPAINT_QT_UI_QT_CONTROLLER_H_

#include <QMap>
#include <QQueue>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QVector>

#include <filesystem>
#include <optional>

#include "UIController.h"
#ifndef OURPAINT_WASM
#include "fileAssociation/ProjectFileAssociationManager.h"
#endif
#include "UIObserver.h"
#include "Application/UIManager.h"
#include "Widgets/NotificationManager.h"

namespace app {
    class UIController;
}

class QtViewport;


namespace QtApp {
    class QtViewport;

    class QtUIController final : public QObject {
        Q_OBJECT

    public:
        explicit QtUIController(app::UIController& controller);
        void     start();
#ifndef OURPAINT_WASM
        void     openFilesFromCommandLine(const QStringList& paths);
#endif
        ~QtUIController() override;

    private:
        friend class UIObserver;
        enum class UiElement {
            FileMenuButton,
            ApplicationMenuButton,
            CreateDocumentTabButton,
            OpenDocumentMenuAction,
            OpenScriptMenuAction,
            SaveDocumentMenuAction,
            SaveAllDocumentsMenuAction,
            ExportMenuAction,
            ExportPngMenuAction,
            ExportJpgMenuAction,
            ExportPdfMenuAction,
            ExportSvgMenuAction,
            ExportOurPaintMenuAction,
            AboutApplicationMenuAction,
            UndoButton,
            RedoButton,
            DocumentTabsButton,
            DocumentTabsPanel,
            SketchingNavigationButton,
            AppearanceNavigationButton,
            ConsoleButton,
            ConstructionTreeButton,
            SettingsButton,
            SelectDocumentTabAction,
            RenameDocumentTabAction,
            CloseDocumentTabAction,
            DeleteDocumentAction,
#ifndef OURPAINT_WASM
            DetachDocumentAction,
            ReturnToMainButton
#endif
        };

        enum class CloseIntent {
            None,
            MainDocument,
#ifndef OURPAINT_WASM
            LightEditor,
#endif
            Application
        };

        // Document data and files
        QVector<UI::DocumentInfo>::iterator       findDocument(UI::DocumentID documentId);
        QVector<UI::DocumentInfo>::const_iterator findDocument(UI::DocumentID documentId) const;
        bool                                      isDocumentModified(UI::DocumentID documentId) const;
        bool                                      isOpen(UI::DocumentID documentId) const;
        void                                      handleStartPageShown();
        void                                      startPageDocumentInfos();
        void                                      openDocumentFile(const QString& path);
        void                                      renameFromStartPage(const QString& documentPath,
                                 const QString&                                      requestedName);
        void deleteDocument(const QString& path);
        void   deleteDocument(UI::DocumentID documentId);
        void  updateDocumentPath(UI::DocumentID documentId, const std::filesystem::path& path);
        QString   initialSavePath(const UI::DocumentInfo& document) const;
        void     createNewDocument(const QString& requestedName = {});

        // Saving and close decisions
        void handleApplicationCloseRequested();
        void processApplicationClose();
        void handleUnsavedChangesChoice(UI::DocumentID documentId,
                                        UI::UnsavedChangesChoice choice);
        void handleSavePathSelected(UI::DocumentID documentId, const QString& fullPath);
        void beginSaveAllDocuments();
        void processSaveAllDocuments();
        void finishSaveAllDocument(UI::DocumentID documentId);
        void requestDocumentSave(UI::DocumentID documentId,
                                 CloseIntent closeIntent = CloseIntent::None);
        void renameDocument(const UI::ActionRequest& request);
        void renameFromTab(UI::DocumentID documentId,
                           const QString& requestedName);
        void requestCloseConfirmation(UI::DocumentID documentId, CloseIntent closeIntent);
        void finishCloseIntent(UI::DocumentID documentId, CloseIntent closeIntent);
        void cancelCloseIntent(CloseIntent closeIntent);
        void cancelApplicationClose();
#ifndef OURPAINT_WASM
        void handleLightEditorCloseRequested(UI::DocumentID documentId);
#endif

        // Views and renderers
        void handleActiveDocumentChanged(UI::DocumentID documentId);
        void ensureMainRenderer();
        static QtApp::QtViewport* createRenderer();
        void closeOpenDocument(app::DocumentId documentId);
        void closeDocument(UI::DocumentID documentId);
        void closeDocumentNow(UI::DocumentID documentId);
#ifndef OURPAINT_WASM
        void returnDocumentToMain(UI::DocumentID documentId);
        void detachDocument(UI::DocumentID documentId);
#endif
        void attach(app::ViewId view);
        void handleMainEditorClosed();
#ifndef OURPAINT_WASM
        void handleLightEditorClosed(UI::DocumentID documentId);
#endif

        // Actions and settings
        void handleParameterAccepted(UI::DocumentID documentId,
                                     UI::ConstraintType constraint,
                                     double value);
        void handleActionRequest(const UI::ActionRequest& request);
#ifdef OURPAINT_WASM
        void handleDocumentDownloadConfirmed(UI::DocumentID documentId);
#endif
        void handleSettingChanged(const UI::SettingsChangePayload& change);
#ifndef OURPAINT_WASM
        void handleProjectFileAssociationChoice(bool registerAssociation, bool dontAskAgain);
#endif
        void setToolButtonsHighlighted(const QVector<UI::SketchAction>& actions,
                                       bool highlighted);
        void handleToolActivatedForDocument(UI::DocumentID documentId,
                                            UI::SketchAction action);
        void selectTool(UI::DocumentID documentId, ToolId tool,
                        std::optional<double> value = {});

        // UIManager operations and notifications
        void updateDof(int dof);
        void setButtonsActive(const QVector<UI::ActionId>& buttons, bool active);
        void setButtonsVisible(const QVector<UI::ActionId>& buttons, bool visible);
        void setConstraintsVisible(const QVector<UI::ConstraintType>& constraints,
                                   bool visible);
        void setOnlyConstraintsVisible(const QVector<UI::ConstraintType>& constraints);
        void setUiElementsEnabled(const QVector<UiElement>& elements, bool enabled);
        void setUiElementsActive(const QVector<UiElement>& elements, bool active);
        void setUiElementsVisible(const QVector<UiElement>& elements, bool visible);
        void addDocumentTab(const UI::DocumentInfo& document);
        void closeDocumentTab(UI::DocumentID documentId);
        void setToolNavigationPage(UI::ToolStackPage page);
        void setDocumentTabsVisible(bool visible);
        void setDocumentDof(UI::DocumentID documentId, int value);
        void notifyUser(UI::TextId textId, const QString& value,
                        UI::NotificationSeverity severity);
        void notifyUser(const QString& message, UI::NotificationSeverity severity);
        void notifyDocumentSaved(UI::DocumentID documentId);

        // Observer bridge
        void onViewClosing(app::ViewId view);
        void onActiveViewChanged(app::ViewId view);
        void onSelectedToolChanged(app::ViewId view, ToolId tool);
        void onRedrawRequested(app::ViewId view);
        void presentActiveTool(const QVector<ToolId>& tools);
        app::UIController&      controller_;
#ifndef OURPAINT_WASM
        ProjectFileAssociationManager associationManager_;
#endif
        UI::UIManager           uiManager_;
        UI::NotificationManager notificationManager_;

        QPointer<QtApp::QtViewport>                    mainRenderer_;
        QVector<app::ViewId>                           mainWindowViews_;
        app::ViewId                                    mainActiveView_ = app::InvalidViewId;
#ifndef OURPAINT_WASM
        QMap<app::ViewId, QPointer<QtApp::QtViewport>> lightWindowViews_;
#endif
        QVector<UI::DocumentInfo>                      documents_;
        QVector<UI::DocumentFileInfo>                recentDocumentInfos_;
        QMap<UI::DocumentID, CloseIntent>              pendingCloseIntents_;
        QQueue<UI::DocumentID>                         applicationCloseQueue_;
        QQueue<UI::DocumentID>                         saveAllQueue_;

        bool           applicationClosePending_ = false;
        bool           saveAllPending_          = false;
        bool           startPageVisible_        = false;
        bool           started_                 = false;
        UI::DocumentID nameIndex                = 0;

        QtApp::UIObserver observer_;

    };
}

#endif //OURPAINT_OURPAINT_QT_UI_QT_CONTROLLER_H_
