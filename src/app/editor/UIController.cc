#include "UIController.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

#include "DocumentView.h"
#ifndef OURPAINT_WASM
#include "ProjectFileAssociation.h"
#endif

using namespace app;

UIController::UIController() = default;
UIController::~UIController() { clearDocumentViews(); }

void UIController::setViewportStyle(const ViewportStyle& style) {
    viewportStyle_ = style;
    for (const auto& [id, view] : views_) {
        requestRedraw(id);
    }
}

DocumentId UIController::createDocument(std::string name) {
    if (name.empty()) {
        return InvalidDocumentId;
    }
    return addDocument(std::make_unique<core::Document>(name));
}

std::string UIController::documentName(DocumentId id) const {
    const core::Document* document = manager_.at(id);
    return document ? document->name() : std::string{};
}

FileResult<bool> UIController::renameDocument(
    const std::filesystem::path& path, const std::string& name) {
    return renameRecentDocumentFile(path, name);
}

FileResult<bool> UIController::renameDocument(
    DocumentId id, const std::string& name) {
    using Result = FileResult<bool>;

    auto* document = manager_.at(id);
    if (!document || name.empty()) {
        return Result::failure(FileError{
            {},
            FileStage::ValidatePath,
            std::make_error_code(std::errc::invalid_argument),
            {}
        });
    }

    const auto path = documentPath(id);
    if (!path.empty()) {
        return renameDocument(path, name);
    }

    if (std::as_const(*document).name() == name) {
        return Result::success(false);
    }

    document->name() = name;
    return Result::success(true);
}

ViewId UIController::createDocumentView(DocumentId id) {
    auto* document = manager_.at(id);
    if (!document) {
        return InvalidViewId;
    }
    if (nextViewId_ == 0) {
        throw std::overflow_error("View IDs exhausted");
    }
    const ViewId view{nextViewId_++};
    auto state = std::make_unique<DocumentView>(*document, id, viewportStyle_);
    state->editorSession_.setToolChangedCallback([this, view](ToolId tool) {
        if (observer_) {
            observer_->toolChanged(view, tool);
        }
    });
    state->viewportController_.setSiblingRedrawCallback([this, id, view] {
        for (const auto& [other, entry] : views_) {
            if (other != view && entry->id_ == id) {
                requestRedraw(other);
            }
        }
    });
    views_.emplace(view, std::move(state));
    return view;
}

ViewportController* UIController::findViewport(ViewId view) {
    const auto it = views_.find(view);
    return it == views_.end() ? nullptr : &it->second->viewportController_;
}

DocumentId UIController::documentOf(ViewId view) const {
    const auto it = views_.find(view);
    return it == views_.end() ? InvalidDocumentId : it->second->id_;
}

void UIController::closeDocumentView(ViewId view) {
    const auto it = views_.find(view);
    if (it == views_.end()) {
        return;
    }
    it->second->editorSession_.setToolChangedCallback({});
    it->second->editorSession_.activeTool()->cancel();
    for (auto sibling : documentViews(it->second->id_)) {
        if (sibling != view) {
            requestRedraw(sibling);
        }
    }
    if (observer_) {
        observer_->viewAboutToClose(view);
    }
    views_.erase(it);
    if (active_ == view) {
        active_ = InvalidViewId;
        setActiveDocumentView(views_.empty() ? InvalidViewId : views_.begin()->first);
    }
}

void UIController::clearDocumentViews() {
    // Do not activate intermediate tabs while closing all views.
    const bool hadActiveView = active_ != InvalidViewId;
    active_ = InvalidViewId;
    while (!views_.empty()) {
        closeDocumentView(views_.begin()->first);
    }
    if (hadActiveView && observer_) {
        observer_->activeViewChanged(InvalidViewId);
    }
}

void UIController::setActiveDocumentView(ViewId view) {
    if (view != InvalidViewId && !views_.contains(view)) {
        return;
    }
    if (view != active_) {
        if (const auto old = views_.find(active_); old != views_.end()) {
            old->second->editorSession_.activeTool()->cancel();
            for (auto sibling : documentViews(old->second->id_)) {
                requestRedraw(sibling);
            }
        }
        active_ = view;
    }
    if (observer_) {
        observer_->activeViewChanged(view);
    }
}

void UIController::selectActiveObjects(ViewId view)
{
    if (view == InvalidViewId) {return;}

    const auto it = views_.find(view);
    if (it == views_.end() || !it->second){ return;}

    DocumentView& v = *it->second;
    SnapTool* snap_tool = v.editorSession_.snapTool();
    if (!snap_tool) {return;}

    if (snap_tool->refreshActiveObject()) {
        snap_tool->refreshActiveVisual();
    }

    for (const auto sibling : documentViews(v.id_)) {
        requestRedraw(sibling);
    }
}

void UIController::selectTool(ViewId view, ToolId tool, std::optional<double> value) {
    if (const auto it = views_.find(view); it != views_.end()) {
        it->second->editorSession_.selectTool(tool, value);
        for (auto sibling : documentViews(it->second->id_)) {
            requestRedraw(sibling);
        }
    }
}

bool UIController::canToggleConstruction(ViewId view) const {
    const auto it = views_.find(view);
    return it != views_.end() && it->second->editorSession_.canToggleConstruction();
}

std::optional<ToolId> UIController::activeToolId(ViewId view) const {
    const auto it = views_.find(view);
    return it == views_.end() ? std::nullopt : std::optional{it->second->editorSession_.activeToolId()};
}

void UIController::requestRedraw(ViewId view) {
    if (auto* viewport = findViewport(view)) {
        viewport->dirty_ = true;
        if (observer_) {
            observer_->redrawRequested(view);
        }
    }
}

void UIController::setSnapOption(const snap::SnapId, const bool) {
    // Snap option behavior will be added to the application controller later.
}

void UIController::endInteractions() {
    for (auto& [id, view] : views_) {
        view->editorSession_.activeTool()->cancel();
        requestRedraw(id);
    }
}

void UIController::exportDocument(DocumentId document,
        FileFormat& format) {

}

void UIController::cancelActionDocument(DocumentId document,
        CancelType& type) {}

bool UIController::updateSettings(const Settings::SettingsChangePayload& payload) {
    if (!settings_.updateSettings(payload)) {
        return false;
    }
    return settings_.save();
}

#ifndef OURPAINT_WASM
bool UIController::isProjectFileAssociationSupported() const {
    return ProjectFileAssociation::isSupported();
}

bool UIController::isProjectFileAssociationRegistered() const {
    return ProjectFileAssociation::isRegistered();
}

bool UIController::registerProjectFileAssociation() const {
    return ProjectFileAssociation::registerApplication();
}
#endif

void UIController::saveSetting() {
    settings_.save();
}


std::vector<ViewId> UIController::documentViews(DocumentId document) const {
    std::vector<ViewId> result;
    for (const auto& [id, view] : views_) {
        if (view->id_ == document) {
            result.push_back(id);
        }
    }
    return result;
}

bool UIController::closeDocument(DocumentId document) {
    if (!manager_.at(document)) {
        return false;
    }
    for (auto view : documentViews(document)) {
        closeDocumentView(view);
    }
    documentStates_.erase(document);
    std::erase(documents_, document);
    return manager_.closeDocument(document);
}

int UIController::getDOFs(DocumentId id) const {
    auto* document = manager_.at(id);
    if (!document) {
        return -1;
    }
    auto result = document->sketch().diagnose();
    if (!result || !result.value().degreesOfFreedom.has_value()) {
        return -1;
    }
    return result.value().degreesOfFreedom.value();
}

void UIController::setSolverType(DocumentId id, SolverType type) {
    auto* document = manager_.at(id);
    if (!document) {
        return;
    }
    document->sketch().setSolverType(type);
}

UIController::SolverType UIController::getSolverType(DocumentId id) const {
    auto* document = manager_.at(id);
    if (!document) {
        return SolverType::Unknown;
    }
    return document->sketch().getSolverType();
}


