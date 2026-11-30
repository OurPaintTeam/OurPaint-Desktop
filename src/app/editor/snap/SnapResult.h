#ifndef OURPAINT_SNAP_RESULT_H_
#define OURPAINT_SNAP_RESULT_H_

#include <vector>

#include "SnapTypes.h"
#include "sketch/SketchTypes.h"

namespace snap {

struct PointSnap {
    PointSnapTypes kind = PointSnapTypes::None;
    core::sketch::GeometryRef firstObject{core::sketch::EntityId{0}, core::sketch::SubElement::Whole};
    core::sketch::GeometryRef secondObject{core::sketch::EntityId{0}, core::sketch::SubElement::Whole};
    bool operator==(const PointSnap&) const = default;
};

struct DirectionSnap {
    DirectionSnapTypes kind = DirectionSnapTypes::None;
    core::sketch::GeometryRef object{core::sketch::EntityId{0}, core::sketch::SubElement::Whole};
    bool operator==(const DirectionSnap&) const = default;
};

struct RaySnap {
    TypeRays type = TypeRays::None;
    core::sketch::GeometryRef sourceObject{core::sketch::EntityId{0}, core::sketch::SubElement::Whole};
    core::sketch::Line2 ray;
    bool operator==(const RaySnap&) const = default;
};

struct RaysSnap {
    RaySnap firstRaySnap;
    RaySnap secondRaySnap;
    bool operator==(const RaysSnap&) const = default;
};

struct SnapResult {
    bool empty = true;
    core::sketch::Point2 point;
    PointSnap pointSnap;
    DirectionSnap directionSnap;
    RaysSnap raysSnap;

    void appendSnap(const PointSnap& source) noexcept {
        if (pointSnap.kind == PointSnapTypes::None && source.kind != PointSnapTypes::None) {
            pointSnap = source;
        }
    }

    void appendSnap(const DirectionSnap& source) noexcept {
        if (directionSnap.kind == DirectionSnapTypes::None && source.kind != DirectionSnapTypes::None) {
            directionSnap = source;
        }
    }
};

struct SnapCandidate {
    SnapResult result;
    double distancePixels = 0.0;
    int priority = 0;
    // Independently detected active guide rays carried through candidate merging.
    std::vector<RaySnap> participatingRays;
};

} // namespace snap

#endif
