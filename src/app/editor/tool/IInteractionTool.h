#ifndef OURPAINT_APPLICATION_IINTERACTIONTOOL_H_
#define OURPAINT_APPLICATION_IINTERACTIONTOOL_H_

#include <algorithm>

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
    std::vector<core::sketch::GeometryRef> activeObjects_;
    const app::ConstraintLayout& constraintLayout_;

    virtual void snapVisualClear()
    {
        snap_results_ = {};
        overlay_.clearSnap();
    }

    virtual void snapVisual(const snap::SnapRequest& request)
    {
        snapVisualClear();

        const auto results = snap_.getSnapCandidates(request);

        if (results.snaps.empty())
        {
            app::SnapFeedback feedback;
            for (const auto& ref : activeObjects_)
            {
                feedback.sources.push_back(ref);
            }
            overlay_.setSnapFeedback(std::move(feedback));
            return;
        }

        snap_results_ = results;

        app::SnapFeedback feedback;
        feedback.position = results.point.position;

        for (const auto& ref : activeObjects_)
        {
            feedback.sources.push_back(ref);
        }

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

    virtual bool applySnapConstraint(const snap::SnapResult& results,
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

    void updateActiveFromPicker(const input::MouseMoveEvent& e)
    {
        const auto hit = picker_.pickAtScreenLogical(e.x, e.y, constraintLayout_);
        if (!hit) { return; }

        const auto* geom = std::get_if<GeometryPickResult>(&*hit);
        if (!geom) { return; }

        const auto ent = document_.sketch().entity(geom->ref.entity);
        if (!ent || !std::holds_alternative<core::sketch::Line2>(ent.value().geometry))
        {
            return;
        }

        const auto it = std::find_if(activeObjects_.begin(), activeObjects_.end(),
                                     [&](const auto& r) { return r.entity == geom->ref.entity; });
        if (it != activeObjects_.end())
        {
            const auto ref = *it;
            activeObjects_.erase(it);
            activeObjects_.push_back(ref);
            return;
        }

        if (activeObjects_.size() >= 2)
        {
            activeObjects_.erase(activeObjects_.begin());
        }
        activeObjects_.push_back(geom->ref);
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

    virtual void onMouseMove(const input::MouseMoveEvent& e) = 0;
    virtual void onMouseButton(const input::MouseButtonEvent& e) = 0;
    virtual void onKey(const input::KeyEvent& e) = 0;

    // true => cancel handled by tool
    // false => nothing to cancel, caller may switch tool
    virtual bool cancel() = 0;
};

#endif  // ! OURPAINT_APPLICATION_IINTERACTIONTOOL_H_
