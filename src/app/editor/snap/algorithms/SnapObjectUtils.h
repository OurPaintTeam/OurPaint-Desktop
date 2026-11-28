#ifndef OURPAINT_SNAP_OBJECT_UTILS_H_
#define OURPAINT_SNAP_OBJECT_UTILS_H_

#include <vector>

#include "../SnapSystem.h"
#include "SnapGeometryTypes.h"

namespace snap::util {

bool isForbidden(GeometryRef ref, const std::vector<GeometryRef>& forbidden) noexcept;
bool isForbiddenEntity(core::sketch::EntityId id, const std::vector<GeometryRef>& forbidden) noexcept;
void setSnapObjects(SnapResult::Snap& snap, SnapKind kind, GeometryRef first,
                    GeometryRef second = GeometryRef{core::sketch::EntityId{0}, core::sketch::SubElement::Whole}) noexcept;
std::vector<GeometryRef> snapObjects(const SnapResult::Snap& snap);

} // namespace snap::util

#endif // OURPAINT_SNAP_OBJECT_UTILS_H_
