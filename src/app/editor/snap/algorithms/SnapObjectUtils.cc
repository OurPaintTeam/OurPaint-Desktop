#include "SnapObjectUtils.h"

namespace snap::util {
bool isForbidden(GeometryRef ref, const std::vector<GeometryRef>& forbidden) noexcept {
    for (const auto& blocked : forbidden) {
        if (blocked.entity != ref.entity) {
            continue;
        }
        if (blocked.sub == core::sketch::SubElement::Whole) {
            return true;
        }
        if (blocked.sub != ref.sub) {
            continue;
        }
        // Control references identify an individual control point. A block on
        // one index must not suppress every control point of the same curve.
        if (ref.sub != core::sketch::SubElement::Control || blocked.index == ref.index) {
            return true;
        }
    }
    return false;
}

bool isForbiddenEntity(core::sketch::EntityId id, const std::vector<GeometryRef>& forbidden) noexcept {
    return isForbidden(GeometryRef{id, core::sketch::SubElement::Whole}, forbidden);
}

PointSnapTypes pointSnapTypeForRef(GeometryRef ref) noexcept {
    switch (ref.sub) {
        case core::sketch::SubElement::Whole:
            return PointSnapTypes::IndependentPoint;
        case core::sketch::SubElement::Start:
        case core::sketch::SubElement::End:
            return PointSnapTypes::Endpoint;
        case core::sketch::SubElement::Center:
            return PointSnapTypes::Center;
        case core::sketch::SubElement::Control:
            return PointSnapTypes::ControlPoint;
    }
    return PointSnapTypes::None;
}

void setSnapObjects(PointSnap& snap, PointSnapTypes kind, GeometryRef first, GeometryRef second) noexcept {
    snap.kind         = kind;
    snap.firstObject  = first;
    snap.secondObject = second;
}

void setSnapObjects(DirectionSnap& snap, DirectionSnapTypes kind, GeometryRef first, GeometryRef) noexcept {
    snap.kind   = kind;
    snap.object = first;
}

std::vector<GeometryRef> snapObjects(const PointSnap& snap) {
    std::vector<GeometryRef> result;
    if (snap.kind == PointSnapTypes::None) {
        return result;
    }
    result.push_back(snap.firstObject);
    if (snap.secondObject.entity.get() != 0) {
        result.push_back(snap.secondObject);
    }
    return result;
}

std::vector<GeometryRef> snapObjects(const DirectionSnap& snap) {
    if (snap.kind == DirectionSnapTypes::None) {
        return {};
    }
    return {snap.object};
}
} // namespace snap::util
