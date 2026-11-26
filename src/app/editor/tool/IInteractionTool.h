#ifndef OURPAINT_APPLICATION_IINTERACTIONTOOL_H_
#define OURPAINT_APPLICATION_IINTERACTIONTOOL_H_

#include <algorithm>
#include <cstdint>
#include <chrono>

#include "../render/snap/SnapFeedback.h"
#include "Document.h"
#include "InputEvents.h"
#include "OverlayModel.h"
#include "SnapSystem.h"
#include "Cpu2dPicker.h"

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
    bool                  hasLastMouseEvent_ = false;


    void snapVisualClear()
    {
        snap_results_ = {};
        overlay_.clearSnap();
    }

    void snapVisual(const snap::SnapRequest& request)
    {
        snapVisualClear();

        lastRequest_ = request;

        const auto results = snap_.getSnapCandidates(request);

        app::SnapFeedback feedback;
        for (const auto& ref : activeObjects_)
        {
            feedback.sources.push_back(ref);
        }

        if (results.snaps.empty())
        {
            overlay_.setSnapFeedback(std::move(feedback));
            return;
        }

        snap_results_ = results;

        feedback.position = results.point.position;

        for (const auto& snap_result : results.snaps)
        {
            switch (snap_result.kind)
            {
            case snap::SnapKind::None:
                {
                }
                break;
            case snap::SnapKind::Collinear:
                feedback.glyph = app::SnapGlyph::Direction;
                for (const auto& g : snap_result.guides)
                    feedback.guides.push_back({g, app::SnapGuideExtent::InfiniteLine});
                for (const auto& ref : snap_result.objects)
                    feedback.sources.push_back(ref);
                break;

            case snap::SnapKind::Coincident:
                {
                    feedback.glyph = app::SnapGlyph::Point;
                    for (const auto& ref : snap_result.objects)
                        feedback.sources.push_back(ref);
                }
                break;

            case snap::SnapKind::Midpoint:
                feedback.glyph = app::SnapGlyph::Midpoint;
                for (const auto& ref : snap_result.objects)
                    feedback.sources.push_back(ref);
                break;

            case snap::SnapKind::Intersection:
            case snap::SnapKind::ExtendedIntersection:
            case snap::SnapKind::VirtualIntersection:
                feedback.glyph = app::SnapGlyph::Intersection;
                for (const auto& g : snap_result.guides)
                    feedback.guides.push_back({g, app::SnapGuideExtent::Segment});
                for (const auto& ref : snap_result.objects)
                    feedback.sources.push_back(ref);
                break;

            case snap::SnapKind::Parallel:
            case snap::SnapKind::Perpendicular:
                feedback.glyph = app::SnapGlyph::Direction;
                for (const auto& g : snap_result.guides)
                    feedback.guides.push_back({g, app::SnapGuideExtent::InfiniteLine});
                for (const auto& ref : snap_result.objects)
                    feedback.sources.push_back(ref);
                break;

            case snap::SnapKind::Horizontal:
            case snap::SnapKind::Vertical:
                break;

            case snap::SnapKind::Tangent:
                feedback.glyph = app::SnapGlyph::Point;
                for (const auto& ref : snap_result.objects)
                    feedback.sources.push_back(ref);
                break;

            default:
                overlay_.clearSnap();
                return;
            }
        }

        overlay_.setSnapFeedback(std::move(feedback));
    }

    bool applySnapConstraint(const snap::SnapResult& results,
                             const core::sketch::EntityId& id)
    {
        using SK = snap::SnapKind;
        using CT = core::sketch::ConstraintType;

        for (const auto& snap_result : results.snaps)
        {
            switch (snap_result.kind)
            {
            case SK::Coincident:

            case SK::Midpoint:
            case SK::ExtendedIntersection:
            case SK::Intersection:
            case SK::VirtualIntersection:
                return true;
            case SK::Horizontal:
                {
                    const core::sketch::GeometryRef startRef{id, core::sketch::SubElement::Start};
                    const core::sketch::GeometryRef endRef{id, core::sketch::SubElement::End};
                    const core::sketch::GeometryRef body{id, core::sketch::SubElement::Whole};

                    core::sketch::ConstraintDefinition def;
                    def.type = CT::Horizontal;
                    def.refs = {body};

                    if (const auto status = document_.sketch().validateConstraint(def); !status)
                    {
                        return false;
                    }

                    const auto res = document_.sketch().addConstraint(def);
                    if (!res)
                    {
                        return false;
                    }
                    return res.value().constraint.has_value();
                }
            case SK::Vertical:
                {
                    const core::sketch::GeometryRef startRef{id, core::sketch::SubElement::Start};
                    const core::sketch::GeometryRef endRef{id, core::sketch::SubElement::End};
                    const core::sketch::GeometryRef body{id, core::sketch::SubElement::Whole};

                    core::sketch::ConstraintDefinition def;
                    def.type = CT::Vertical;
                    def.refs = {body};

                    if (const auto status = document_.sketch().validateConstraint(def); !status)
                    {
                        return false;
                    }

                    const auto res = document_.sketch().addConstraint(def);
                    if (!res)
                    {
                        return false;
                    }
                    return res.value().constraint.has_value();
                }
            case SK::Tangent:
            case SK::Parallel:
            case SK::Perpendicular:
            case SK::None:
            default:
                return false;
            }
        }

        return false;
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

        const auto it = std::ranges::find_if(activeObjects_,
                                             [&](const auto& r) { return r.entity == geom->ref.entity; });
        if (it != activeObjects_.end())
        {
            activeObjects_.erase(it);
            activeObjects_.push_back(geom->ref);
        }
        else
        {
            if (activeObjects_.size() >= 2) activeObjects_.erase(activeObjects_.begin());
            activeObjects_.push_back(geom->ref);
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
