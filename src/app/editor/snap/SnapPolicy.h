#ifndef OURPAINT_SNAP_POLICY_H_
#define OURPAINT_SNAP_POLICY_H_

#include <array>
#include <cstddef>

#include "SnapTypes.h"

namespace snap
{
    template <typename Enum, std::size_t Size>
    struct AllowedTypes
    {
        std::array<Enum, Size> values{};
        std::size_t count = 0;

        constexpr bool contains(Enum value) const noexcept
        {
            for (std::size_t index = 0; index < count; ++index)
            {
                if (values[index] == value)
                {
                    return true;
                }
            }
            return false;
        }

        constexpr bool empty() const noexcept
        {
            return count == 0;
        }
    };

    struct SnapPolicy
    {
        AllowedTypes<PointSnapTypes, 3> pointTypes;
        AllowedTypes<DirectionSnapTypes, 5> directionTypes;
        AllowedTypes<TypeRays, 6> rayTypes;

        constexpr bool allows(PointSnapTypes type) const noexcept
        {
            return pointTypes.contains(type);
        }

        constexpr bool allows(DirectionSnapTypes type) const noexcept
        {
            return directionTypes.contains(type);
        }

        constexpr bool allows(TypeRays type) const noexcept
        {
            return rayTypes.contains(type);
        }

        constexpr bool empty() const noexcept
        {
            return pointTypes.empty() && directionTypes.empty() && rayTypes.empty();
        }
    };

    constexpr SnapPolicy snapPolicyFor(PrimitiveType primitive, DrawState state) noexcept
    {
        constexpr AllowedTypes<PointSnapTypes, 3> pointSnaps{
            {
                PointSnapTypes::Coincident,
                PointSnapTypes::Midpoint,
                PointSnapTypes::Intersection
            },
            3
        };

        constexpr AllowedTypes<DirectionSnapTypes, 5> ordinaryDirections{
            {
                DirectionSnapTypes::Horizontal,
                DirectionSnapTypes::Vertical,
                DirectionSnapTypes::Parallel,
                DirectionSnapTypes::Perpendicular,
                DirectionSnapTypes::None
            },
            4
        };

        constexpr AllowedTypes<DirectionSnapTypes, 5> lineEndDirections{
            {
                DirectionSnapTypes::Horizontal,
                DirectionSnapTypes::Vertical,
                DirectionSnapTypes::Parallel,
                DirectionSnapTypes::Perpendicular,
                DirectionSnapTypes::Tangent
            },
            5
        };

        constexpr AllowedTypes<TypeRays, 6> alignmentRays{
            {
                TypeRays::HorizontalRay,
                TypeRays::VerticalRay,
                TypeRays::PerpendicularRay,
                TypeRays::ContinuationRay
            },
            4
        };

        constexpr AllowedTypes<TypeRays, 6> lineEndRays{
            {
                TypeRays::HorizontalRay,
                TypeRays::VerticalRay,
                TypeRays::PerpendicularRay,
                TypeRays::ContinuationRay,
                TypeRays::TangentRay,
                TypeRays::CircleCenterRay
            },
            6
        };

        switch (primitive)
        {
        case PrimitiveType::Point:
            if (state == DrawState::Center || state == DrawState::Start || state == DrawState::End)
            {
                return {pointSnaps, ordinaryDirections, alignmentRays};
            }
            break;
        case PrimitiveType::Line:
            if (state == DrawState::Start)
            {
                return {pointSnaps, ordinaryDirections, alignmentRays};
            }
            if (state == DrawState::End)
            {
                return {pointSnaps, lineEndDirections, lineEndRays};
            }
            break;
        case PrimitiveType::Circle:
            if (state == DrawState::Center)
            {
                return {pointSnaps, ordinaryDirections, alignmentRays};
            }
            if (state == DrawState::Body)
            {
                return {
                    AllowedTypes<PointSnapTypes, 3>{
                        {PointSnapTypes::Coincident, PointSnapTypes::None, PointSnapTypes::None}, 1
                    },
                    {}, {}
                };
            }
            break;
        case PrimitiveType::Arc:
            if (state == DrawState::Center || state == DrawState::Start || state == DrawState::End)
            {
                return {pointSnaps, ordinaryDirections, alignmentRays};
            }
            if (state == DrawState::Body)
            {
                return {
                    AllowedTypes<PointSnapTypes, 3>{
                        {PointSnapTypes::Coincident, PointSnapTypes::None, PointSnapTypes::None}, 1
                    },
                    {}, {}
                };
            }
            break;
        case PrimitiveType::None:
            break;
        }
        return {};
    }
} // namespace snap

#endif
