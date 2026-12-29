#ifndef OURPAINT_SNAP_POLICY_H_
#define OURPAINT_SNAP_POLICY_H_

#include <array>
#include <cstddef>

#include "SnapTypes.h"

namespace snap {
struct SnapTolerancePolicy {
    double pointCapturePixels = 12.0;
    double circleSquareCapturePixels = 12.0;
    double angularToleranceDegrees = 15.0;
    double worldGeometryEpsilon = 1e-8;
    double directionVectorEpsilon = 1e-12;
    double rayParameterEpsilon = 1e-8;
    double rayCollinearityEpsilon = 1e-7;
    double geometryMatchEpsilon = 1e-7;
    double minimumLineEndPixels = 0.5;
};


inline constexpr SnapTolerancePolicy kDefaultSnapTolerances{};


template <typename Enum, std::size_t Size>
struct AllowedTypes {
    std::array<Enum, Size> values{};
    std::size_t count = 0;


    constexpr bool contains(Enum value) const noexcept {
        for (std::size_t i = 0; i < count; ++i) {
            if (values[i] == value) {
                return true;
            }
        }
        return false;
    }


    constexpr bool empty() const noexcept {
        return count == 0;
    }
};


enum class RaysMode { None, Classic, Pro };


enum class SnapConstraintClass { Hard, Soft, Directional };


constexpr bool isAllowedCombination(SnapConstraintClass a, SnapConstraintClass b) noexcept {
    if (a == SnapConstraintClass::Hard && b == SnapConstraintClass::Directional) {
        return true;
    }
    if (a == SnapConstraintClass::Directional && b == SnapConstraintClass::Hard) {
        return true;
    }
    if (a == SnapConstraintClass::Soft && b == SnapConstraintClass::Directional) {
        return true;
    }
    if (a == SnapConstraintClass::Directional && b == SnapConstraintClass::Soft) {
        return true;
    }
    return a == SnapConstraintClass::Directional && b == SnapConstraintClass::Directional;
}


struct SnapPolicy {
    AllowedTypes<PointSnapTypes, 9> pointTypes{};
    AllowedTypes<DirectionSnapTypes, 5> directionTypes{};
    AllowedTypes<TypeRays, 7> rayTypes{};
    SnapTolerancePolicy tolerances{};
    RaysMode raysMode = RaysMode::None;


    constexpr bool allows(PointSnapTypes type) const noexcept {
        return pointTypes.contains(type);
    }


    constexpr bool allows(DirectionSnapTypes type) const noexcept {
        return directionTypes.contains(type);
    }


    constexpr bool allows(TypeRays type) const noexcept {
        return rayTypes.contains(type);
    }


    constexpr bool hasPointSnap() const noexcept {
        return !pointTypes.empty();
    }


    constexpr bool hasDirectionSnap() const noexcept {
        return !directionTypes.empty();
    }


    constexpr bool hasRaysSnap() const noexcept {
        return raysMode != RaysMode::None;
    }


    constexpr bool allowsCombination(SnapConstraintClass a, SnapConstraintClass b) const noexcept {
        return isAllowedCombination(a, b);
    }


    constexpr bool empty() const noexcept {
        return !hasPointSnap() && !hasDirectionSnap() && !hasRaysSnap();
    }
};


// Category-local priorities documented in SnapDocumentation.md.
constexpr int pointSnapPriority(PointSnapTypes type) noexcept {
    switch (type) {
        case PointSnapTypes::Body:
            return 1;
        case PointSnapTypes::Quadrant:
            return 2;
        case PointSnapTypes::IndependentPoint:
        case PointSnapTypes::Endpoint:
        case PointSnapTypes::ControlPoint:
            return 3;
        case PointSnapTypes::Center:
            return 4;
        case PointSnapTypes::Midpoint:
            return 5;
        case PointSnapTypes::Intersection:
            return 6;
        case PointSnapTypes::Tangent:
            return 7;
        case PointSnapTypes::None:
            return 0;
    }
    return 0;
}


constexpr int directionSnapPriority(DirectionSnapTypes type) noexcept {
    switch (type) {
        case DirectionSnapTypes::Horizontal:
        case DirectionSnapTypes::Vertical:
            return 1;
        case DirectionSnapTypes::Parallel:
            return 2;
        case DirectionSnapTypes::Perpendicular:
            return 3;
        case DirectionSnapTypes::Tangent:
            return 4;
        case DirectionSnapTypes::None:
            return 0;
    }
    return 0;
}


constexpr int raysSnapPriority(TypeRays type) noexcept {
    switch (type) {
        case TypeRays::HorizontalRay:
        case TypeRays::VerticalRay:
            return 2;
        case TypeRays::PerpendicularRay:
        case TypeRays::ArcMidpointRay:
            return 3;
        case TypeRays::ContinuationRay:
            return 4;
        case TypeRays::CircleCenterRay:
            return 5;
        case TypeRays::TangentRay:
            return 6;
        case TypeRays::None:
            return 0;
    }
    return 0;
}


enum class SnapMechanism { Rays, Point, Direction };


constexpr int snapMechanismWeight(SnapMechanism mechanism) noexcept {
    switch (mechanism) {
        case SnapMechanism::Rays:
            return 1;
        case SnapMechanism::Point:
            return 2;
        case SnapMechanism::Direction:
            return 3;
    }
    return 0;
}


constexpr SnapPolicy snapPolicyFor(PrimitiveType primitive, DrawState state) noexcept {
    // PointSnap types are selected by the requested PrimitiveType/DrawState,
    // not by the source entity kind. Body states allow center references and
    // tangency, but deliberately do not allow the generic Body snap.
    constexpr AllowedTypes<PointSnapTypes, 9> standardPointTypes{{PointSnapTypes::IndependentPoint, PointSnapTypes::Quadrant, PointSnapTypes::Endpoint,
                                                                  PointSnapTypes::Midpoint, PointSnapTypes::Intersection, PointSnapTypes::Center,
                                                                  PointSnapTypes::Body, PointSnapTypes::ControlPoint},
                                                                 8};
    constexpr AllowedTypes<PointSnapTypes, 9> bodyPointTypes{{PointSnapTypes::IndependentPoint, PointSnapTypes::Quadrant, PointSnapTypes::Endpoint,
                                                              PointSnapTypes::Midpoint, PointSnapTypes::Intersection, PointSnapTypes::ControlPoint,
                                                              PointSnapTypes::Tangent},
                                                             7};
    constexpr AllowedTypes<DirectionSnapTypes, 5> lineEndDirections{{DirectionSnapTypes::Tangent, DirectionSnapTypes::Horizontal, DirectionSnapTypes::Vertical,
                                                                     DirectionSnapTypes::Parallel, DirectionSnapTypes::Perpendicular},
                                                                    5};
    constexpr AllowedTypes<TypeRays, 7> classicRays{{TypeRays::HorizontalRay, TypeRays::VerticalRay, TypeRays::PerpendicularRay, TypeRays::ContinuationRay,
                                                 TypeRays::ArcMidpointRay}, 5};
    constexpr AllowedTypes<TypeRays, 7> proRays{{TypeRays::HorizontalRay, TypeRays::VerticalRay, TypeRays::PerpendicularRay, TypeRays::TangentRay,
                                                 TypeRays::CircleCenterRay, TypeRays::ContinuationRay, TypeRays::ArcMidpointRay},
                                                7};

    switch (primitive) {
        case PrimitiveType::Point:
            if (state == DrawState::Start) {
                return {standardPointTypes, {}, classicRays, {}, RaysMode::Classic};
            }
            break;
        case PrimitiveType::Line:
            if (state == DrawState::Start) {
                return {standardPointTypes, {}, classicRays, {}, RaysMode::Classic};
            }
            if (state == DrawState::End) {
                return {standardPointTypes, lineEndDirections, proRays, {}, RaysMode::Pro};
            }
            break;
        case PrimitiveType::Circle:
            if (state == DrawState::Center) {
                return {standardPointTypes, {}, classicRays, {}, RaysMode::Classic};
            }
            if (state == DrawState::Body) {
                return {bodyPointTypes, {}, classicRays, {}, RaysMode::Classic};
            }
            break;
        case PrimitiveType::Arc:
            if (state == DrawState::Start || state == DrawState::End || state == DrawState::Center) {
                return {standardPointTypes, {}, classicRays, {}, RaysMode::Classic};
            }
            if (state == DrawState::Body) {
                return {bodyPointTypes, {}, classicRays, {}, RaysMode::Classic};
            }
            break;
        case PrimitiveType::Nurbs:
            if (state == DrawState::Control) {
                return {standardPointTypes, {}, classicRays, {}, RaysMode::Classic};
            }
            break;
        case PrimitiveType::None:
            break;
    }
    return {};
}


static_assert(pointSnapPriority(PointSnapTypes::IndependentPoint) == 3);
static_assert(pointSnapPriority(PointSnapTypes::Endpoint) == 3);
static_assert(pointSnapPriority(PointSnapTypes::ControlPoint) == 3);
static_assert(pointSnapPriority(PointSnapTypes::Intersection) == 6);
static_assert(pointSnapPriority(PointSnapTypes::Tangent) == 7);
static_assert(directionSnapPriority(DirectionSnapTypes::Tangent) == 4);
static_assert(raysSnapPriority(TypeRays::TangentRay) == 6);
static_assert(snapMechanismWeight(SnapMechanism::Direction) == 3);
static_assert(snapMechanismWeight(SnapMechanism::Point) == 2);
static_assert(snapMechanismWeight(SnapMechanism::Rays) == 1);
static_assert(snapPolicyFor(PrimitiveType::Line, DrawState::End).hasDirectionSnap());
static_assert(snapPolicyFor(PrimitiveType::Line, DrawState::Start).raysMode == RaysMode::Classic);
static_assert(snapPolicyFor(PrimitiveType::Point, DrawState::End).empty());
static_assert(snapPolicyFor(PrimitiveType::Circle, DrawState::Body).allows(PointSnapTypes::Tangent));
static_assert(!snapPolicyFor(PrimitiveType::Circle, DrawState::Body).allows(PointSnapTypes::Center));
static_assert(snapPolicyFor(PrimitiveType::Arc, DrawState::Body).allows(PointSnapTypes::Midpoint));
static_assert(snapPolicyFor(PrimitiveType::Nurbs, DrawState::Control).hasPointSnap());
static_assert(snapPolicyFor(PrimitiveType::Nurbs, DrawState::Start).empty());
} // namespace snap

#endif  // OURPAINT_SNAP_POLICY_H_