#ifndef OURPAINT_SNAP_TYPES_H_
#define OURPAINT_SNAP_TYPES_H_

#include <cstdint>

namespace snap {

enum class ActionType { None, Draw, Move };
enum class PrimitiveType { None, Point, Line, Circle, Arc };
enum class DrawState { None, Center, Body, Start, End };

enum class TypeRays {
    None, HorizontalRay, VerticalRay, PerpendicularRay, TangentRay,
    CircleCenterRay, ContinuationRay
};

enum class PointSnapTypes { None, Coincident, Midpoint, Intersection };
enum class DirectionSnapTypes { None, Tangent, Horizontal, Vertical, Parallel, Perpendicular };

// Internal collector vocabulary. Alignment is a guide relation, not a public
// DirectionSnap category; it is retained for the existing guide collectors.
enum class SnapKind {
    None, Coincident, Midpoint, Intersection, Tangent, Horizontal, Vertical,
    Parallel, Perpendicular, Alignment, AlignmentCoincident
};

enum class SnapMask : std::uint32_t {
    None = 0,
    Coincident = 1u << 0,
    Midpoint = 1u << 1,
    Intersection = 1u << 2,
    Alignment = 1u << 3,
    AlignmentCoincident = 1u << 4,
    Direction = 1u << 5,
    Tangent = 1u << 6
};

constexpr SnapMask operator|(SnapMask a, SnapMask b) noexcept {
    return static_cast<SnapMask>(static_cast<std::uint32_t>(a) | static_cast<std::uint32_t>(b));
}
constexpr SnapMask operator&(SnapMask a, SnapMask b) noexcept {
    return static_cast<SnapMask>(static_cast<std::uint32_t>(a) & static_cast<std::uint32_t>(b));
}
constexpr bool hasSnap(SnapMask mask, SnapMask value) noexcept {
    return (mask & value) != SnapMask::None;
}

// The drawing-state matrix is deliberately centralized: collectors remain
// independent, while this function decides which families are applicable.
constexpr SnapMask snapMaskFor(PrimitiveType primitive, DrawState state) noexcept {
    if (primitive == PrimitiveType::None || state == DrawState::None) {
        return SnapMask::None;
    }
    const auto point = SnapMask::Coincident | SnapMask::Intersection;
    const auto linePoint = point | SnapMask::Midpoint;
    switch (primitive) {
    case PrimitiveType::Point:
        return (state == DrawState::Start || state == DrawState::End)
            ? linePoint | SnapMask::Alignment | SnapMask::AlignmentCoincident
            : SnapMask::None;
    case PrimitiveType::Line:
        if (state == DrawState::Start) {
            return linePoint | SnapMask::Alignment | SnapMask::AlignmentCoincident;
        }
        if (state == DrawState::End) {
            return linePoint | SnapMask::Direction | SnapMask::Tangent |
                   SnapMask::Alignment | SnapMask::AlignmentCoincident;
        }
        return SnapMask::None;
    case PrimitiveType::Circle:
        if (state == DrawState::Center) {
            return linePoint | SnapMask::Alignment | SnapMask::AlignmentCoincident;
        }
        if (state == DrawState::Body) {
            return point | SnapMask::Tangent;
        }
        return SnapMask::None;
    case PrimitiveType::Arc:
        if (state == DrawState::Center || state == DrawState::Start || state == DrawState::End) {
            return linePoint | SnapMask::Alignment | SnapMask::AlignmentCoincident;
        }
        if (state == DrawState::Body) {
            return point | SnapMask::Tangent;
        }
        return SnapMask::None;
    case PrimitiveType::None: break;
    }
    return SnapMask::None;
}

} // namespace snap
#endif
