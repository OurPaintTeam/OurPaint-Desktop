#include "CameraMetrics.h"
#include "GeometryQueries.h"
#include "SnapObjectUtils.h"
#include "geometry/primitives/VectorMath.h"

#include <algorithm>

namespace snap::collectors::midpoint
{
    namespace
    {
        constexpr double kTolerancePixels = 12.0;
    }

    std::vector<SnapCandidate> collect(const SnapRequest& request,
                                       const core::sketch::Sketch& sketch, const render::Camera2D& camera)
    {
        std::vector<SnapCandidate> candidates;
        if ((request.primitive == PrimitiveType::Circle || request.primitive == PrimitiveType::Arc) &&
            request.drawState == DrawState::Body)
        {
            return candidates;
        }
        auto entities = sketch.lines();
        if (!entities)
        {
            return candidates;
        }

        for (const auto& entity : entities.value())
        {
            const core::sketch::GeometryRef ref{entity.id, core::sketch::SubElement::Whole};
            if (util::isForbidden(ref, request.forbiddenObjects))
            {
                continue;
            }

            auto midpoint = util::midpointOf(entity);
            if (!midpoint)
            {
                continue;
            }

            const double distance = util::distancePixels(camera, request.cursor, *midpoint);
            if (distance > kTolerancePixels)
            {
                continue;
            }

            SnapCandidate candidate;
            candidate.result.empty = false;
            candidate.result.point = core::sketch::Point2{*midpoint};
            util::setSnapObjects(candidate.result.pointSnap, PointSnapTypes::Midpoint, ref);
            candidate.distancePixels = distance;
            candidate.priority = 400;
            candidates.push_back(std::move(candidate));
        }

        std::stable_sort(candidates.begin(), candidates.end(), [](const auto& a, const auto& b)
        {
            if (a.priority != b.priority)
            {
                return a.priority > b.priority;
            }
            return a.distancePixels < b.distancePixels;
        });
        return candidates;
    }
}
