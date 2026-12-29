#include "SnapTool.h"

#include <utility>

#include "Document.h"
#include "GeometryTypes.h"
#include "OverlayModel.h"
#include "Picker.h"
#include "SnapSystem.h"
#include "constraints/ConstraintLayout.h"

SnapTool::SnapTool(core::Document& document, OverlayModel& overlay, Picker& picker,
                   const app::ConstraintLayout& constraintLayout, const snap::SnapSystem& snap)
    : document_(document), overlay_(overlay), picker_(picker), constraintLayout_(constraintLayout),
      snap_(snap)
{
}
snap::SnapResult SnapTool::currentResult() {
    return currentResult_;
}

snap::SnapResult SnapTool::pushSnapResult() {
    results_.push_back(currentResult_);
    return currentResult_;
}

snap::SnapResult SnapTool::popSnapResult() {
    if (results_.empty()) {
        return {};
    }

    snap::SnapResult result = std::move(results_.back());
    results_.pop_back();
    return result;
}

void SnapTool::clearSnaps()
{
    results_.clear();
}

void SnapTool::snapVisualClear()
{
    currentResult_ = {};
    overlay_.clearSnap();
}



void SnapTool::snapVisual(snap::SnapRequest& request)
{
    if (!isSnap)
    {
        return;
    }
    snapVisualClear();

    request.activeObjects = activeObjects_;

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

    currentResult_ = *result;
    feedback.position = currentResult_.point.position;

    const auto isSet = [](const core::sketch::GeometryRef& r)
    {
        return r.entity != core::sketch::EntityId{0};
    };

    // PointSnap
    {
        const auto& ps = currentResult_.pointSnap;
        if (ps.kind != snap::PointSnapTypes::None)
        {
            if (isSet(ps.firstObject)) { feedback.sources.push_back(ps.firstObject); }
            if (isSet(ps.secondObject)) { feedback.sources.push_back(ps.secondObject); }

            if (feedback.glyph == app::SnapGlyph::None)
            {
                using PT = snap::PointSnapTypes;
                switch (ps.kind)
                {
                case PT::IndependentPoint:
                    case PT::ControlPoint:
                    case PT::Quadrant:
                    case PT::Endpoint:
                    case PT::Center:
                    case PT::Body:
                    feedback.glyph = ps.firstObject.sub == core::sketch::SubElement::Whole
                                         ? app::SnapGlyph::Point
                                         : app::SnapGlyph::Endpoint;
                    break;
                case PT::Midpoint:
                    feedback.glyph = app::SnapGlyph::Midpoint;
                    break;
                    case PT::Tangent:
                case PT::Intersection:
                    feedback.glyph = app::SnapGlyph::Intersection;
                    break;
                default:
                    break;
                }
            }
        }
    }

    // DirectionSnap
    {
        const auto& ds = currentResult_.directionSnap;
        if (ds.kind != snap::DirectionSnapTypes::None)
        {
            if (isSet(ds.object)) { feedback.sources.push_back(ds.object); }

            if (feedback.glyph == app::SnapGlyph::None)
            {
                using DT = snap::DirectionSnapTypes;
                switch (ds.kind)
                {
                case DT::Tangent:
                    feedback.glyph = app::SnapGlyph::Point;
                    break;
                case DT::Horizontal:
                case DT::Vertical:
                case DT::Parallel:
                case DT::Perpendicular:
                    feedback.glyph = app::SnapGlyph::Direction;
                    break;
                default:
                    break;
                }
            }
        }
    }

    // RaysSnap
    const auto addRayGuide = [&](const snap::RaySnap& r)
    {
        if (r.type == snap::TypeRays::None) { return; }
        feedback.guides.push_back({r.ray, app::SnapGuideExtent::Segment});
    };
    const auto& rays = currentResult_.raysSnap;
    addRayGuide(rays.firstRaySnap);
    addRayGuide(rays.secondRaySnap);

    // Keep the radius visible for a point snap to the arc midpoint even
    // when the arc was not activated or another ray won candidate selection.
    const auto& pointSnap = currentResult_.pointSnap;
    if (pointSnap.kind == snap::PointSnapTypes::Midpoint)
    {
        const auto isMidpointGuide = [&](const snap::RaySnap& ray)
        {
            return ray.type == snap::TypeRays::ArcMidpointRay &&
                   ray.sourceObject.entity == pointSnap.firstObject.entity;
        };
        if (!isMidpointGuide(rays.firstRaySnap) && !isMidpointGuide(rays.secondRaySnap))
        {
            const auto entity = document_.sketch().entity(pointSnap.firstObject.entity);
            if (entity)
            {
                if (const auto* arc = std::get_if<core::sketch::Arc2>(&entity.value().geometry))
                {
                    feedback.guides.push_back({{arc->center, feedback.position}, app::SnapGuideExtent::Segment});
                }
            }
        }
    }

    if (feedback.glyph == app::SnapGlyph::None)
    {
        feedback.glyph = app::SnapGlyph::Direction;
    }

    overlay_.setSnapFeedback(std::move(feedback));
}

bool SnapTool::applySnapConstraint(const snap::SnapResult& result,
                                   const core::sketch::GeometryRef& newPoint) const
{
    if (!isSnap)
    {
        return false;
    }
    using PT = snap::PointSnapTypes;
    using DT = snap::DirectionSnapTypes;
    using TR = snap::TypeRays;
    using CT = core::sketch::ConstraintType;
    using core::sketch::GeometryRef;
    using core::sketch::SubElement;

    if (result.empty) { return false; }

    const auto isSet = [](const GeometryRef& r)
    {
        return r.entity != core::sketch::EntityId{0};
    };

    const GeometryRef body{newPoint.entity, SubElement::Whole};

    bool applied = false;
    const auto add = [&](CT type, std::vector<GeometryRef> refs)
    {
        core::sketch::ConstraintDefinition def;
        def.type = type;
        def.refs = std::move(refs);
        if (!document_.sketch().validateConstraint(def)) { return; }
        const auto res = document_.sketch().addConstraint(def);
        if (!res || !res.value().constraint) { return; }
        applied = true;
    };

    // PointSnap -> Coincident / Midpoint / Coincident=2 for Intersection
    const auto& ps = result.pointSnap;
    switch (ps.kind)
    {

    case PT::IndependentPoint:
        case PT::Quadrant:
        case PT::Endpoint:
        case PT::Center:
        case PT::Body:
        case PT::ControlPoint:
        if (isSet(ps.firstObject))
        {
            add(CT::Coincident, {newPoint, ps.firstObject});
        }
        break;

    case PT::Midpoint:
        if (isSet(ps.firstObject))
        {
            add(CT::Midpoint, {newPoint, ps.firstObject});
        }
        break;

    case PT::Intersection:
        if (isSet(ps.firstObject)) { add(CT::Coincident, {newPoint, ps.firstObject}); }
        if (isSet(ps.secondObject)) { add(CT::Coincident, {newPoint, ps.secondObject}); }
        break;
        case PT::Tangent: {
            if (isSet(ps.firstObject)) { add(CT::Tangent, {body, ps.firstObject}); }
            else if (isSet(ps.secondObject)) { add(CT::Tangent, {body, ps.secondObject}); }
        }
            break;
    default:
        break;
    }

    // DirectionSnap
    const auto& ds = result.directionSnap;
    switch (ds.kind)
    {
    case DT::Tangent:
        if (isSet(ds.object)) add(CT::Tangent, {body, ds.object});
        break;
    case DT::Horizontal:
        add(CT::Horizontal, {body});
        break;
    case DT::Vertical:
        add(CT::Vertical, {body});
        break;
    case DT::Parallel:
        if (isSet(ds.object)) add(CT::Parallel, {body, ds.object});
        break;
    case DT::Perpendicular:
        if (isSet(ds.object)) add(CT::Perpendicular, {body, ds.object});
        break;
    default:
        break;
    }

    // RaysSnap — only ContinuationRay
    const auto applyContinuation = [&](const snap::RaySnap& r)
    {
        if (r.type != TR::ContinuationRay) { return; }
        if (!isSet(r.sourceObject)) { return; }
        add(CT::Coincident, {newPoint, r.sourceObject});
    };
    applyContinuation(result.raysSnap.firstRaySnap);
    applyContinuation(result.raysSnap.secondRaySnap);

    return applied;
}

bool SnapTool::updateActiveFromPicker(const input::MouseMoveEvent& e)
{
    if (!isSnap)
    {
        return false;
    }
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


void SnapTool::clearActiveSnap()
{
    activeObjects_.clear();
}

bool SnapTool::refreshActiveObject()
{
    if (!isSnap)
    {
        return false;;
    }
    if (!hasLastMouseEvent_)
    {
        return false;
    }
    return updateActiveFromPicker(lastMouseEvent_);
}


void SnapTool::refreshActiveVisual()
{
    if (!isSnap)
    {
        return;
    }
    if (lastRequest_.action != snap::ActionType::None)
    {
        lastRequest_.activeObjects = activeObjects_;
        snapVisual(lastRequest_);
    }
}

void SnapTool::setSnapFlag(const bool flag)
{
    isSnap = flag;
    if (!isSnap)
    {
        snapVisualClear();
    }
}
