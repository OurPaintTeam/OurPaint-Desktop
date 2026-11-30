#include "SnapObjectUtils.h"

namespace snap::util {
namespace {
PointSnapTypes toPointSnapType(SnapKind kind) noexcept {
    switch (kind) {
    case SnapKind::Coincident:
        return PointSnapTypes::Coincident;
    case SnapKind::Midpoint:
        return PointSnapTypes::Midpoint;
    case SnapKind::Intersection:
        return PointSnapTypes::Intersection;
    default:
        return PointSnapTypes::None;
    }
}

DirectionSnapTypes toDirectionSnapType(SnapKind kind) noexcept {
    switch (kind) {
    case SnapKind::Tangent:
        return DirectionSnapTypes::Tangent;
    case SnapKind::Horizontal:
        return DirectionSnapTypes::Horizontal;
    case SnapKind::Vertical:
        return DirectionSnapTypes::Vertical;
    case SnapKind::Parallel:
        return DirectionSnapTypes::Parallel;
    case SnapKind::Perpendicular:
        return DirectionSnapTypes::Perpendicular;
    default:
        return DirectionSnapTypes::None;
    }
}
}

bool isForbidden(GeometryRef ref, const std::vector<GeometryRef>& forbidden) noexcept {
    for (const auto& blocked : forbidden) {
        if (blocked.entity == ref.entity &&
            (blocked.sub == core::sketch::SubElement::Whole || blocked.sub == ref.sub)) {
            return true;
        }
    }
    return false;
}

bool isForbiddenEntity(core::sketch::EntityId id, const std::vector<GeometryRef>& forbidden) noexcept {
    return isForbidden(GeometryRef{id, core::sketch::SubElement::Whole}, forbidden);
}

void setSnapObjects(PointSnap& snap, SnapKind kind, GeometryRef first, GeometryRef second) noexcept {
    snap.kind = toPointSnapType(kind);
    snap.firstObject = first;
    snap.secondObject = second;
}

void setSnapObjects(DirectionSnap& snap, SnapKind kind, GeometryRef first, GeometryRef) noexcept {
    snap.kind = toDirectionSnapType(kind);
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
