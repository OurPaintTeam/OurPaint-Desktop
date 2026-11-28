#include "SnapObjectUtils.h"

namespace snap::util {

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

void setSnapObjects(SnapResult::Snap& snap, SnapKind kind, GeometryRef first, GeometryRef second) noexcept {
    snap.kind = kind;
    snap.firstObject = first;
    snap.secondObject = second;
}

std::vector<GeometryRef> snapObjects(const SnapResult::Snap& snap) {
    std::vector<GeometryRef> result;
    if (snap.kind == SnapKind::None) {
        return result;
    }
    result.push_back(snap.firstObject);
    if (snap.secondObject.entity.get() != 0) {
        result.push_back(snap.secondObject);
    }
    return result;
}

} // namespace snap::util
