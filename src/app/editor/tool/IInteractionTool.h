#ifndef OURPAINT_APPLICATION_IINTERACTIONTOOL_H_
#define OURPAINT_APPLICATION_IINTERACTIONTOOL_H_

#include <algorithm>
#include <cstdint>
#include <chrono>
#include <iostream>
#include <optional>
#include <utility>
#include <vector>

#include "../render/snap/SnapFeedback.h"
#include "Document.h"
#include "InputEvents.h"
#include "OverlayModel.h"
#include "SnapSystem.h"
#include "Cpu2dPicker.h"
#include "GeometryTypes.h"

namespace {
    std::optional<app::SnapGlyph> glyphForKind(
        snap::SnapKind kind,
        const core::sketch::GeometryRef& primary)
    {
        using SK = snap::SnapKind;
        switch (kind)
        {
        case SK::Coincident:
            return primary.sub == core::sketch::SubElement::Whole
                       ? app::SnapGlyph::Point
                       : app::SnapGlyph::Endpoint;

        case SK::Midpoint:
            return app::SnapGlyph::Midpoint;

        case SK::Intersection:
            return app::SnapGlyph::Intersection;

        case SK::Tangent:
            return app::SnapGlyph::Point;

        case SK::Alignment:
        case SK::AlignmentCoincident:
        case SK::Parallel:
        case SK::Perpendicular:
        case SK::Horizontal:
        case SK::Vertical:
            return app::SnapGlyph::Direction;

        default:
            return std::nullopt;
        }
    }
} // namespace

namespace core
{
    class Document;
}

class Cpu2dPicker;

namespace render
{
    class Camera2D;
}

class OverlayModel;

namespace snap
{
    class SnapSystem;
}

namespace app
{
    class ConstraintLayout;
}

class IInteractionTool
{
protected:
    core::Document& document_;
    render::Camera2D& camera_;
    snap::SnapSystem& snap_;
    OverlayModel& overlay_;
    Cpu2dPicker& picker_;
    snap::SnapResult snap_results_;
    snap::SnapRequest lastRequest_;
    std::vector<core::sketch::GeometryRef> activeObjects_;
    const app::ConstraintLayout& constraintLayout_;
    core::sketch::GeometryRef hoveredRef_;
    std::chrono::steady_clock::time_point hoverStart_{};
    bool hoverCaptured_ = false;
    input::MouseMoveEvent lastMouseEvent_{};
    bool hasLastMouseEvent_ = false;


    void snapVisualClear()
    {
        snap_results_ = {};
        overlay_.clearSnap();
    }

    void snapVisual(const snap::SnapRequest& request)
    {
        snapVisualClear();
        lastRequest_ = request;

        const auto result = snap_.getSnapCandidates(request);

        app::SnapFeedback feedback;
        for (const auto& ref : activeObjects_)
        {
            feedback.sources.push_back(ref);
        }

        if (!result || result->empty)
        {
            overlay_.setSnapFeedback(std::move(feedback));
            return;
        }

        snap_results_ = *result;
        feedback.position = snap_results_.point.position;

        for (const auto& g : snap_results_.guides)
        {
            feedback.guides.push_back({g, app::SnapGuideExtent::Segment});
        }

        const auto isSet = [](const core::sketch::GeometryRef& r) {
            return r.entity != core::sketch::EntityId{0};
        };

        for (const auto* snap : { &snap_results_.firstSnap, &snap_results_.secondSnap })
        {
            std::cout<<"1"<<std::endl;
            if (snap->kind == snap::SnapKind::None)
            {
                std::cout<<"2"<<std::endl;
                continue;
            }

            const auto glyph = glyphForKind(snap->kind, snap->firstObject);
            if (!glyph)
            {
                std::cout<<"3"<<std::endl;
                continue;
            }

            if (feedback.glyph == app::SnapGlyph::None)
            {
                std::cout<<"4"<<std::endl;
                feedback.glyph = *glyph;
            }

            if (isSet(snap->firstObject)){     std::cout<<"5"<<std::endl; feedback.sources.push_back(snap->firstObject);}
            if (isSet(snap->secondObject)) {     std::cout<<"6"<<std::endl; feedback.sources.push_back(snap->secondObject);}
        }

        if (feedback.glyph == app::SnapGlyph::None)
        {
            overlay_.clearSnap();
            return;
        }

        overlay_.setSnapFeedback(std::move(feedback));
    }

    bool applySnapConstraint(const snap::SnapResult& result,
                             const core::sketch::GeometryRef& newPoint)
    {
        using SK = snap::SnapKind;
        using CT = core::sketch::ConstraintType;
        using core::sketch::GeometryRef;
        using core::sketch::SubElement;

        if (result.empty) return false;

        const auto isSet = [](const GeometryRef& r)
        {
            return r.entity != core::sketch::EntityId{0};
        };

        const auto& first = result.firstSnap;
        const auto& second = result.secondSnap;
        const auto kind = first.kind != SK::None ? first.kind : second.kind;
        const auto& s = first.kind != SK::None ? first : second;

        const auto& targetA = s.firstObject;
        const auto& targetB = s.secondObject;

        const GeometryRef body{newPoint.entity, SubElement::Whole};

        bool applied = false;
        const auto add = [&](CT type, std::vector<GeometryRef> refs)
        {
            core::sketch::ConstraintDefinition def;
            def.type = type;
            def.refs = std::move(refs);
            if (!document_.sketch().validateConstraint(def)) return;
            const auto res = document_.sketch().addConstraint(def);
            if (!res || !res.value().constraint) return;
            applied = true;
        };

        switch (kind)
        {
        case SK::Coincident:
        case SK::AlignmentCoincident:
            if (isSet(targetA)) add(CT::Coincident, {newPoint, targetA});
            break;

        case SK::Midpoint:
            if (isSet(targetA)) add(CT::Midpoint, {newPoint, targetA});
            break;

        case SK::Intersection:
            if (isSet(targetA)) add(CT::Coincident, {newPoint, targetA});
            if (isSet(targetB)) add(CT::Coincident, {newPoint, targetB});
            break;

        case SK::Horizontal: add(CT::Horizontal, {body});
            break;
        case SK::Vertical: add(CT::Vertical, {body});
            break;

        case SK::Parallel:
            if (isSet(targetA)) add(CT::Parallel, {body, targetA});
            break;
        case SK::Perpendicular:
            if (isSet(targetA)) add(CT::Perpendicular, {body, targetA});
            break;
        case SK::Tangent:
            if (isSet(targetA)) add(CT::Tangent, {body, targetA});
            break;

        default:
            break;
        }

        return applied;
    }

    bool updateActiveFromPicker(const input::MouseMoveEvent& e)
    {
        lastMouseEvent_ = e;
        hasLastMouseEvent_ = true;

        const auto hit = picker_.pickAtScreenLogical(e.x, e.y, constraintLayout_);

        if (!hit)
        {
            hoveredRef_ = geometry::GeometryRef();
            hoverCaptured_ = false;
            return false;
        }

        const auto* geom = std::get_if<GeometryPickResult>(&*hit);
        if (!geom)
        {
            hoveredRef_ = geometry::GeometryRef();
            hoverCaptured_ = false;
            return false;
        }

        if (!document_.sketch().entity(geom->ref.entity))
        {
            hoveredRef_ = geometry::GeometryRef();
            hoverCaptured_ = false;
            return false;
        }

        if (hoveredRef_.entity != geom->ref.entity)
        {
            hoveredRef_ = geom->ref;
            hoverStart_ = std::chrono::steady_clock::now();
            hoverCaptured_ = false;
            return false;
        }

        hoveredRef_ = geom->ref;

        if (hoverCaptured_) { return false; }
        if (std::chrono::steady_clock::now() - hoverStart_ < std::chrono::milliseconds(500)) { return false; }

        // A picked sub-element activates the whole entity: line/arc body for
        // an endpoint, circle/arc body for a centre. Snaps work on entities,
        // so keep the active reference at Whole level.
        const core::sketch::GeometryRef wholeRef{geom->ref.entity, core::sketch::SubElement::Whole};
        const auto it = std::ranges::find_if(activeObjects_,
                                             [&](const auto& r) { return r.entity == wholeRef.entity; });
        if (it != activeObjects_.end())
        {
            activeObjects_.erase(it);
            activeObjects_.push_back(wholeRef);
        }
        else
        {
            if (activeObjects_.size() >= 2) activeObjects_.erase(activeObjects_.begin());
            activeObjects_.push_back(wholeRef);
        }
        hoverCaptured_ = true;
        return true;
    }

public:
    IInteractionTool(core::Document& document,
                     render::Camera2D& camera,
                     snap::SnapSystem& snap,
                     OverlayModel& overlay,
                     Cpu2dPicker& picker,
                     const app::ConstraintLayout& constraintLayout)
        : document_(document)
          , camera_(camera)
          , snap_(snap)
          , overlay_(overlay)
          , picker_(picker)
          , constraintLayout_(constraintLayout)
    {
    }

    virtual ~IInteractionTool()
    {
    }

    void clearActiveSnap()
    {
        activeObjects_.clear();
    }


    bool refreshActiveObject()
    {
        if (!hasLastMouseEvent_)
        {
            return false;
        }
        return updateActiveFromPicker(lastMouseEvent_);
    }

    void refreshActiveVisual()
    {
        if (lastRequest_.action != snap::ActionType::None)
        {
            lastRequest_.activeObjects = activeObjects_;
            snapVisual(lastRequest_);
        }
    }

    virtual void onMouseMove(const input::MouseMoveEvent& e) = 0;
    virtual void onMouseButton(const input::MouseButtonEvent& e) = 0;
    virtual void onKey(const input::KeyEvent& e) = 0;

    // true => cancel handled by tool
    // false => nothing to cancel, caller may switch tool
    virtual bool cancel() = 0;
};

#endif  // ! OURPAINT_APPLICATION_IINTERACTIONTOOL_H_
