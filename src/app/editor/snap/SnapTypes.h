#ifndef OURPAINT_SNAP_TYPES_H_
#define OURPAINT_SNAP_TYPES_H_

#include <cstdint>

namespace snap {

enum class ActionType { None, Draw, Move };
enum class PrimitiveType { None, Point, Line, Circle, Arc };
enum class DrawState { None, Center, Body, Start, End };

enum class SnapKind : std::uint8_t {
    None,
    Coincident,
    Midpoint,
    Intersection,
    Tangent,
    Horizontal,
    Vertical,
    Parallel,
    Perpendicular,
    Alignment,
    AlignmentCoincident
};

enum class SnapMask : std::uint32_t {
    None                = 0,
    Midpoint            = 1u << 0,
    Intersection        = 1u << 1,
    Tangent             = 1u << 2,
    Horizontal          = 1u << 3,
    Vertical            = 1u << 4,
    Parallel            = 1u << 5,
    Perpendicular       = 1u << 6,
    Alignment           = 1u << 7,
    AlignmentCoincident = 1u << 8,
    Coincident          = 1u << 9
};

constexpr SnapMask operator|(SnapMask a, SnapMask b) noexcept {
    return static_cast<SnapMask>(static_cast<std::uint32_t>(a) | static_cast<std::uint32_t>(b));
}
constexpr SnapMask operator&(SnapMask a, SnapMask b) noexcept {
    return static_cast<SnapMask>(static_cast<std::uint32_t>(a) & static_cast<std::uint32_t>(b));
}
constexpr SnapMask& operator|=(SnapMask& a, SnapMask b) noexcept { return a = a | b; }
constexpr SnapMask& operator&=(SnapMask& a, SnapMask b) noexcept { return a = a & b; }
constexpr SnapMask operator~(SnapMask a) noexcept {
    return static_cast<SnapMask>(~static_cast<std::uint32_t>(a));
}
constexpr bool hasSnap(SnapMask mask, SnapMask value) noexcept {
    return (mask & value) != SnapMask::None;
}

constexpr SnapMask PointSnaps = SnapMask::Coincident | SnapMask::Midpoint |
    SnapMask::Intersection | SnapMask::Alignment | SnapMask::AlignmentCoincident;
constexpr SnapMask Direction = SnapMask::Horizontal | SnapMask::Vertical |
    SnapMask::Parallel | SnapMask::Perpendicular;
constexpr SnapMask LineEndSnaps = PointSnaps | Direction | SnapMask::Tangent;
constexpr SnapMask LineStartSnaps = PointSnaps;
constexpr SnapMask CurveBodySnaps = SnapMask::Coincident | SnapMask::Tangent | SnapMask::Intersection;
constexpr SnapMask All = PointSnaps | Direction | SnapMask::Tangent;

constexpr SnapMask snapMaskFor(PrimitiveType primitive, DrawState state) noexcept {
    using M = SnapMask;
    switch (primitive) {
    case PrimitiveType::Point:
        if (state == DrawState::Start || state == DrawState::End) {
            return PointSnaps;
        }
        return M::None;
    case PrimitiveType::Line:
        if (state == DrawState::Start) {
            return LineStartSnaps;
        }
        if (state == DrawState::End) {
            return LineEndSnaps;
        }
        return M::None;
    case PrimitiveType::Circle:
        if (state == DrawState::Center) {
            return PointSnaps;
        }
        if (state == DrawState::Body) {
            return CurveBodySnaps;
        }
        return M::None;
    case PrimitiveType::Arc:
        if (state == DrawState::Center || state == DrawState::Start || state == DrawState::End) {
            return PointSnaps;
        }
        if (state == DrawState::Body) {
            return CurveBodySnaps;
        }
        return M::None;
    case PrimitiveType::None:
        return M::None;
    }
    return M::None;
}

} // namespace snap
#endif // OURPAINT_SNAP_TYPES_H_
