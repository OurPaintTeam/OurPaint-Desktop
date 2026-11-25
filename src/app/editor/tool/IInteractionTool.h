#ifndef OURPAINT_APPLICATION_IINTERACTIONTOOL_H_
#define OURPAINT_APPLICATION_IINTERACTIONTOOL_H_

#include "../render/snap/SnapFeedback.h"
#include "Document.h"
#include "InputEvents.h"
#include "OverlayModel.h"
#include "SnapSystem.h"

namespace core {
class Document;
}

class Cpu2dPicker;
namespace render {
class Camera2D;
}
class OverlayModel;
namespace snap {
class SnapSystem;
}

class IInteractionTool {
protected:
    core::Document& document_;
    render::Camera2D& camera_;
    snap::SnapSystem& snap_;
    OverlayModel& overlay_;
    Cpu2dPicker& picker_;
    snap::SnapResult snap_results_;

    virtual void snapVisualClear() {
        snap_results_ = {};
        overlay_.clearSnap();
    }

    virtual void snapVisual(const snap::SnapRequest& request) {
        snapVisualClear();

        const auto results = snap_.getSnapCandidates(request);

        if (results.snaps.empty()) {
            return;
        }

        snap_results_ = results;

        app::SnapFeedback feedback;

        for (const auto& snap_result : results.snaps) {
            switch (snap_result.kind) {
                case snap::SnapKind::None: {
                } break;
                case snap::SnapKind::Collinear:
                    break;

                case snap::SnapKind::Coincident: {
                    break;
                }

                case snap::SnapKind::Midpoint:
                    break;

                case snap::SnapKind::Intersection:
                    break;

                case snap::SnapKind::ExtendedIntersection:
                    break;

                case snap::SnapKind::VirtualIntersection:
                    break;

                case snap::SnapKind::Parallel:
                case snap::SnapKind::Perpendicular:
                    break;

                case snap::SnapKind::Horizontal:
                case snap::SnapKind::Vertical:
                return;
                    break;

                case snap::SnapKind::Tangent:
                    break;

                case snap::SnapKind::AngleToLine:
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

        for (const auto& snap_result : results.snaps) {
            switch (snap_result.kind) {

            case SK::Coincident:

            case SK::Midpoint:
            case SK::ExtendedIntersection:
            case SK::Intersection:
            case SK::VirtualIntersection:
                return  true;
            case SK::Horizontal:
                {
                    const core::sketch::GeometryRef startRef{id, core::sketch::SubElement::Start};
                    const core::sketch::GeometryRef endRef{id, core::sketch::SubElement::End};
                    const core::sketch::GeometryRef body{id, core::sketch::SubElement::Whole};

                    core::sketch::ConstraintDefinition def;
                    def.type = CT::Horizontal;
                    def.refs = { body };

                    if (const auto status = document_.sketch().validateConstraint(def); !status) {
                        return false;
                    }

                    const auto res = document_.sketch().addConstraint(def);
                    if (!res) {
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
                    def.refs = { body };

                    if (const auto status = document_.sketch().validateConstraint(def); !status) {
                        return false;
                    }

                    const auto res = document_.sketch().addConstraint(def);
                    if (!res) {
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

public:
    IInteractionTool(core::Document& document, render::Camera2D& camera, snap::SnapSystem& snap, OverlayModel& overlay, Cpu2dPicker& picker_)
        : document_(document), camera_(camera), snap_(snap), overlay_(overlay), picker_(picker_) {}

    virtual ~IInteractionTool() {}

    virtual void onMouseMove(const input::MouseMoveEvent& e) = 0;
    virtual void onMouseButton(const input::MouseButtonEvent& e) = 0;
    virtual void onKey(const input::KeyEvent& e) = 0;

    // true => cancel handled by tool
    // false => nothing to cancel, caller may switch tool
    virtual bool cancel() = 0;
};

#endif  // ! OURPAINT_APPLICATION_IINTERACTIONTOOL_H_
