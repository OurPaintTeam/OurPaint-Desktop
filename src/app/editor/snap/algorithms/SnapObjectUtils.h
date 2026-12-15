#ifndef OURPAINT_SNAP_OBJECT_UTILS_H_
#define OURPAINT_SNAP_OBJECT_UTILS_H_

#include <vector>

#include "../SnapResult.h"
#include "SnapGeometryTypes.h"

namespace snap::util {
bool isForbidden(GeometryRef                     ref,
                 const std::vector<GeometryRef>& forbidden) noexcept;

bool isForbiddenEntity(core::sketch::EntityId          id,
                       const std::vector<GeometryRef>& forbidden) noexcept;

PointSnapTypes pointSnapTypeForRef(GeometryRef ref) noexcept;

void setSnapObjects(PointSnap&  snap, PointSnapTypes kind, GeometryRef first,
                    GeometryRef second = GeometryRef{
                            core::sketch::EntityId{0}, core::sketch::SubElement::Whole
                        }) noexcept;
void setSnapObjects(DirectionSnap& snap, DirectionSnapTypes kind, GeometryRef first,
                    GeometryRef    second = GeometryRef{
                            core::sketch::EntityId{0}, core::sketch::SubElement::Whole
                        }) noexcept;
std::vector<GeometryRef> snapObjects(const PointSnap& snap);
std::vector<GeometryRef> snapObjects(const DirectionSnap& snap);
} // namespace snap::util

#endif // OURPAINT_SNAP_OBJECT_UTILS_H_
