#include "QtUIController.h"

#include "viewport/QtViewport.h"
void QtApp::QtUIController::initObserverSignals() {
    QObject::connect(&observer_, &UIObserver::viewClosing,
                     this, &QtUIController::onViewClosing,
                     Qt::DirectConnection);
    QObject::connect(&observer_, &UIObserver::activeChanged,
                     this, &QtUIController::onActiveViewChanged);
    QObject::connect(&observer_, &UIObserver::selectedToolChanged,
                     this, &QtUIController::onSelectedToolChanged);
    QObject::connect(&observer_, &UIObserver::redraw,
                     this, &QtUIController::onRedrawRequested);
}

void QtApp::QtUIController::onViewClosing(const app::ViewId view) {
    app::ViewportController* const viewport = controller_.findViewport(view);
    if (viewport == nullptr) {
        return;
    }

    if (!mainRenderer_.isNull()) {
        mainRenderer_->releaseViewport(viewport);
    }
#ifndef OURPAINT_WASM
    const auto lightRenderer = lightWindowViews_.value(view);
    if (!lightRenderer.isNull()) {
        lightRenderer->releaseViewport(viewport);
    }
#endif
}

void QtApp::QtUIController::onActiveViewChanged(const app::ViewId view) {
    if (view == app::InvalidViewId) {
        mainActiveView_ = app::InvalidViewId;
        presentActiveTool({});
        return;
    }

    const UI::DocumentID documentId = static_cast<UI::DocumentID>(view);
    if (!isOpen(documentId)) {
        return;
    }

    if (mainWindowViews_.contains(view)) {
        mainActiveView_ = view;
        app::ViewportController* const viewport = controller_.findViewport(view);
        if (!mainRenderer_.isNull() && viewport != nullptr) {
            mainRenderer_->showViewport(viewport);
        }
    }

    const auto document = findDocument(documentId);
    if (document != documents_.cend() && document->dof.has_value()) {
        setDocumentDof(documentId, *document->dof);
    }

    if (const auto tool = controller_.activeToolId(view)) {
        presentActiveTool({*tool});
    } else {
        presentActiveTool({});
    }
}

void QtApp::QtUIController::onSelectedToolChanged(const app::ViewId view, const ToolId tool) {
    if (view != controller_.activeDocumentView()) {
        return;
    }

    presentActiveTool({tool});
}

void QtApp::QtUIController::onRedrawRequested(const app::ViewId view) {
    if (controller_.findViewport(view) == nullptr) {
        return;
    }

    const app::DocumentId appDocumentId = controller_.documentOf(view);
    const int degreesOfFreedom = controller_.getDOFs(appDocumentId);
    if (degreesOfFreedom >= 0) {
        setDocumentDof(static_cast<UI::DocumentID>(view),
                       static_cast<quint64>(degreesOfFreedom));
    }

    if (mainActiveView_ == view && !mainRenderer_.isNull()) {
        mainRenderer_->update();
    }

#ifndef OURPAINT_WASM
    const auto lightRenderer = lightWindowViews_.value(view);
    if (!lightRenderer.isNull()) {
        lightRenderer->update();
    }
#endif
}

void QtApp::QtUIController::presentActiveTool(const QVector<ToolId>& tools) {
    QVector<UI::SketchAction> actions;
    actions.reserve(tools.size());

    const auto add = [&actions](auto uiTool) {
        actions.append(UI::SketchAction{uiTool});
    };

    for (const ToolId tool : tools) {
        switch (tool) {
        case ToolId::Point:
            add(UI::PrimitiveType::Point);
            break;
        case ToolId::Line:
            add(UI::PrimitiveType::Line);
            break;
        case ToolId::Polyline:
            add(UI::PrimitiveType::Polyline);
            break;
        case ToolId::CircleByRadius:
            add(UI::PrimitiveType::CircleByRadius);
            break;
        case ToolId::CircleByDiameter:
            add(UI::PrimitiveType::CircleByDiameter);
            break;
        case ToolId::CircleByTwoPoints:
            add(UI::PrimitiveType::CircleThroughTwoPoints);
            break;
        case ToolId::CircleByThreePoints:
            add(UI::PrimitiveType::CircleThroughThreePoints);
            break;
        case ToolId::CircleTangentTwoLines:
            add(UI::PrimitiveType::CircleTangentToTwoLines);
            break;
        case ToolId::CircleTangentThreeLines:
            add(UI::PrimitiveType::CircleTangentToThreeLines);
            break;
        case ToolId::ArcByRadius:
            add(UI::PrimitiveType::ArcByRadius);
            break;
        case ToolId::ArcByDiameter:
            add(UI::PrimitiveType::ArcByDiameter);
            break;
        case ToolId::ArcByThreePoints:
            add(UI::PrimitiveType::ArcThroughThreePoints);
            break;
        case ToolId::Nurbs:
            add(UI::PrimitiveType::Nurbs);
            break;
        case ToolId::Distance:
            add(UI::ConstraintType::Distance);
            break;
        case ToolId::HorizontalDistance:
            add(UI::ConstraintType::HorizontalDistance);
            break;
        case ToolId::VerticalDistance:
            add(UI::ConstraintType::VerticalDistance);
            break;
        case ToolId::Angle:
            add(UI::ConstraintType::Angle);
            break;
        case ToolId::Coincident:
            add(UI::ConstraintType::Coincident);
            break;
        case ToolId::Horizontal:
            add(UI::ConstraintType::Horizontal);
            break;
        case ToolId::Vertical:
            add(UI::ConstraintType::Vertical);
            break;
        case ToolId::Parallel:
            add(UI::ConstraintType::Parallel);
            break;
        case ToolId::Perpendicular:
            add(UI::ConstraintType::Perpendicular);
            break;
        case ToolId::Tangent:
            add(UI::ConstraintType::Tangent);
            break;
        case ToolId::Equal:
            add(UI::ConstraintType::Equal);
            break;
        case ToolId::Fix:
            add(UI::ConstraintType::Fixed);
            break;
        case ToolId::Concentric:
            add(UI::ConstraintType::Concentric);
            break;
        case ToolId::Midpoint:
            add(UI::ConstraintType::Midpoint);
            break;
        case ToolId::Collinear:
            add(UI::ConstraintType::Collinear);
            break;
        case ToolId::Curvature:
            add(UI::ConstraintType::CurvatureG2);
            break;
        case ToolId::Symmetric:
            add(UI::ConstraintType::Symmetric);
            break;
        case ToolId::Construction:
            add(UI::SketchToolType::Construction);
            break;
        default:
            break;
        }
    }

    uiManager_.setToolButtonsHighlighted(actions, true);
}
