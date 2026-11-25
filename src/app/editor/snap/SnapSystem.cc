#include "SnapSystem.h"

#include <cmath>
#include <optional>
#include <utility>
#include <vector>

#include "Camera2D.h"
#include "DirectionCollect.h"
#include "IntersectionCollector.h"
#include "geometry/GeometryMath.h"

namespace snap
{
    namespace
    {
        using namespace core::sketch;

        bool betterCandidate(const SnapCandidate& a, const SnapCandidate& b) noexcept
        {
            return a.priority > b.priority ||
                (a.priority == b.priority && a.distanceSquared < b.distanceSquared);
        }
    } // namespace

    SnapSystem::SnapSystem(const core::sketch::Sketch& sketch, const render::Camera2D& camera)
        : sketch_(sketch), camera_(camera)
    {
    }

    SnapResult SnapSystem::getSnapCandidates(const SnapRequest& request) const
    {
        return parserRequest(request);
    }

    SnapResult SnapSystem::parserRequest(const SnapRequest& snapRequest) const
    {
        if (snapRequest.action == ActionType::Draw)
        {
            return snapForDrawing(snapRequest);
        }
        return SnapResult{};
    }

    SnapResult SnapSystem::snapForDrawing(const SnapRequest& request) const
    {
        SnapResult result;
        if (request.action != ActionType::Draw)
        {
            return result;
        }

        const SnapMask mask = snapMaskFor(request.primitive, request.drawState);
        if (mask == SnapMask::None)
        {
            return result;
        }

        std::optional<SnapCandidate> bestPoint;
        auto consider = [&bestPoint](std::optional<SnapCandidate> c)
        {
            if (!c) return;
            if (!bestPoint || betterCandidate(*c, *bestPoint))
            {
                bestPoint = std::move(c);
            }
        };

        if (hasSnap(mask, SnapKind::Coincident)) consider(collectCoincident(request));
        if (hasSnap(mask, SnapKind::Midpoint)) consider(collectMidpoint(request));
        if (hasSnap(mask, SnapKind::Intersection)) consider(collectIntersection(request));
        if (hasSnap(mask, SnapKind::ExtendedIntersection)) consider(collectExtendedIntersection(request));
        if (hasSnap(mask, SnapKind::VirtualIntersection)) consider(collectVirtualIntersection(request));
        if (hasSnap(mask, SnapKind::Vertical)) consider(collectDirection(request));
        if (hasSnap(mask, SnapKind::Horizontal)) consider(collectDirection(request));

        if (bestPoint)
        {
            result = std::move(bestPoint->result);
        }
        return result;
    }

    std::optional<SnapCandidate> SnapSystem::collectDirection(const SnapRequest& request) const
    {
        if (request.primitive != PrimitiveType::Line ||
            request.drawState != DrawState::End)
        {
            return std::nullopt;
        }
        if (request.anchors.empty())
        {
            return std::nullopt;
        }

        const core::sketch::Vec2& anchor = request.anchors.front().position;
        const core::sketch::Vec2& cursor = request.cursor;

        const double tolPixels = snapTolerancePixels(request.primitive, request.drawState);
        const double tolWorld = camera_.screenLogicalToWorld(tolPixels);

        const double dist = std::hypot(cursor.x - anchor.x, cursor.y - anchor.y);
        if (dist <= 0.0)
        {
            return std::nullopt;
        }

        double tolDegrees = std::atan2(tolWorld, dist) * (180.0 / std::numbers::pi);
        tolDegrees = std::clamp(tolDegrees, 1.0, 15.0);

        const auto axisSnap = detail::collectAxisSnap(cursor, anchor, tolDegrees);
        if (!axisSnap)
        {
            return std::nullopt;
        }

        SnapCandidate candidate;
        candidate.result.point = axisSnap->point;
        candidate.result.snaps.push_back(SnapResult::Snap{
            axisSnap->kind, {}, {axisSnap->guide}
        });

        const double sdx = axisSnap->point.position.x - cursor.x;
        const double sdy = axisSnap->point.position.y - cursor.y;
        candidate.distanceSquared = sdx * sdx + sdy * sdy;
        candidate.priority = snapPriority(axisSnap->kind,
                                          request.primitive,
                                          request.drawState);

        return candidate;
    }

    std::optional<SnapCandidate>
    SnapSystem::collectVirtualIntersection(const SnapRequest& request) const
    {
        const double tolPixels = snapTolerancePixels(request.primitive, request.drawState);
        return intersection_collector::collect(request, sketch_, camera_, tolPixels);
    }

    std::optional<SnapCandidate> SnapSystem::collectCoincident(const SnapRequest& /*request*/) const
    {
        return std::nullopt;
    }

    std::optional<SnapCandidate> SnapSystem::collectMidpoint(const SnapRequest& /*request*/) const
    {
        return std::nullopt;
    }

    std::optional<SnapCandidate> SnapSystem::collectIntersection(const SnapRequest& /*request*/) const
    {
        return std::nullopt;
    }

    std::optional<SnapCandidate> SnapSystem::collectExtendedIntersection(const SnapRequest& /*request*/) const
    {
        return std::nullopt;
    }
} // namespace snap
