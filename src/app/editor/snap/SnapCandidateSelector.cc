#include "SnapCandidateSelector.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "geometry/primitives/VectorMath.h"

namespace snap::resolution
{
    namespace
    {
        constexpr double kConstraintEpsilon = 1e-8;

        struct LineConstraint
        {
            geometry::Vec2 origin;
            geometry::Vec2 direction;
            bool ray;
        };

        std::vector<LineConstraint> constraintsOf(const SnapCandidate& candidate)
        {
            std::vector<LineConstraint> result;
            result.reserve(candidate.directionalConstraints.size() + candidate.participatingRays.size());
            for (const auto& constraint : candidate.directionalConstraints)
            {
                result.push_back({constraint.origin, constraint.direction, constraint.ray});
            }
            for (const auto& ray : candidate.participatingRays)
            {
                result.push_back({
                    ray.ray.start,
                    geometry::math::subtract(ray.ray.end, ray.ray.start), true
                });
            }
            return result;
        }

        bool isTangentCandidate(const SnapCandidate& candidate)
        {
            if (candidate.result.directionSnap.kind == DirectionSnapTypes::Tangent)
            {
                return true;
            }
            return std::any_of(candidate.participatingRays.begin(), candidate.participatingRays.end(),
                               [](const RaySnap& ray) { return ray.type == TypeRays::TangentRay; });
        }

        bool isHorizontalVerticalCandidate(const SnapCandidate& candidate)
        {
            const auto direction = candidate.result.directionSnap.kind;
            if (direction == DirectionSnapTypes::Horizontal || direction == DirectionSnapTypes::Vertical)
            {
                return true;
            }
            return std::any_of(candidate.participatingRays.begin(), candidate.participatingRays.end(),
                               [](const RaySnap& ray)
                               {
                                   return ray.type == TypeRays::HorizontalRay || ray.type == TypeRays::VerticalRay;
                               });
        }

        // Tangent is a geometric constraint. H/V may detect the same cursor/anchor
        // region, but must never replace it or intersect it at the shared origin,
        // which would collapse the tangent result to a zero-length segment.
        bool tangentBeatsHorizontalVertical(const SnapCandidate& tangent,
                                            const SnapCandidate& horizontalVertical)
        {
            return isTangentCandidate(tangent) && isHorizontalVerticalCandidate(horizontalVertical);
        }

        bool satisfies(const geometry::Vec2 point, const LineConstraint& line)
        {
            const double length2 = geometry::math::lengthSquared(line.direction);
            if (!std::isfinite(length2) || length2 <= kConstraintEpsilon * kConstraintEpsilon)
            {
                return false;
            }
            const auto offset = geometry::math::subtract(point, line.origin);
            const double parameter = geometry::math::dot(offset, line.direction) / length2;
            const auto projected = geometry::math::add(line.origin,
                                                       geometry::math::multiply(line.direction, parameter));
            return (!line.ray || parameter >= -kConstraintEpsilon) &&
                geometry::math::distance(point, projected) <= kConstraintEpsilon;
        }

        bool intersect(const LineConstraint& a, const LineConstraint& b, geometry::Vec2& point)
        {
            const double denominator = geometry::math::cross(a.direction, b.direction);
            const auto delta = geometry::math::subtract(b.origin, a.origin);
            if (std::abs(denominator) <= kConstraintEpsilon)
            {
                // Collinear constraints share infinitely many points. Keep the current
                // candidate point if it lies on both; otherwise they cannot merge here.
                return false;
            }
            const double ta = geometry::math::cross(delta, b.direction) / denominator;
            const double tb = geometry::math::cross(delta, a.direction) / denominator;
            if ((a.ray && ta < -kConstraintEpsilon) || (b.ray && tb < -kConstraintEpsilon))
            {
                return false;
            }
            point = geometry::math::add(a.origin, geometry::math::multiply(a.direction, ta));
            return geometry::math::isFinite(point);
        }

        bool solveCommonPoint(const SnapCandidate& selected, const SnapCandidate& candidate,
                              geometry::Vec2& commonPoint)
        {
            const auto firstConstraints = constraintsOf(selected);
            const auto secondConstraints = constraintsOf(candidate);
            std::vector<SoftPositionConstraint> soft = selected.softPositionConstraints;
            soft.insert(soft.end(), candidate.softPositionConstraints.begin(), candidate.softPositionConstraints.end());
            std::vector<LineConstraint> all = firstConstraints;
            all.insert(all.end(), secondConstraints.begin(), secondConstraints.end());

            const bool firstHard = selected.result.pointSnap.kind != PointSnapTypes::None &&
                selected.softPositionConstraints.empty();
            const bool secondHard = candidate.result.pointSnap.kind != PointSnapTypes::None &&
                candidate.softPositionConstraints.empty();
            if (firstHard || secondHard)
            {
                // A non-directional, non-hard candidate is not silently treated as a
                // movable body: it needs an explicit SOFT constraint model/tolerance.
                if (all.empty() && firstHard != secondHard)
                {
                    return false;
                }
                commonPoint = firstHard
                                  ? geometry::Vec2{selected.result.point.position.x, selected.result.point.position.y}
                                  : geometry::Vec2{
                                      candidate.result.point.position.x, candidate.result.point.position.y
                                  };
                if (firstHard && secondHard)
                {
                    const geometry::Vec2 other{candidate.result.point.position.x, candidate.result.point.position.y};
                    if (geometry::math::distance(commonPoint, other) > kConstraintEpsilon)
                    {
                        return false;
                    }
                }
                if (!std::all_of(all.begin(), all.end(), [&](const auto& c) { return satisfies(commonPoint, c); }))
                {
                    return false;
                }
                return std::all_of(soft.begin(), soft.end(), [&](const auto& c)
                {
                    return geometry::math::distance(commonPoint, c.target) <= c.maxDisplacement + kConstraintEpsilon;
                });
            }

            if (all.empty())
            {
                if (!soft.empty())
                {
                    commonPoint = {};
                    for (const auto& constraint : soft)
                    {
                        commonPoint.x += constraint.target.x;
                        commonPoint.y += constraint.target.y;
                    }
                    commonPoint.x /= static_cast<double>(soft.size());
                    commonPoint.y /= static_cast<double>(soft.size());
                    return std::all_of(soft.begin(), soft.end(), [&](const auto& c)
                    {
                        return geometry::math::distance(commonPoint, c.target) <= c.maxDisplacement +
                            kConstraintEpsilon;
                    });
                }
                commonPoint = {selected.result.point.position.x, selected.result.point.position.y};
                const geometry::Vec2 other{candidate.result.point.position.x, candidate.result.point.position.y};
                return geometry::math::distance(commonPoint, other) <= kConstraintEpsilon;
            }

            // Find a common point from the first non-parallel pair, then validate every
            // constraint. This handles any number of simultaneously collected guides.
            bool found = false;
            for (std::size_t i = 0; i < all.size() && !found; ++i)
            {
                for (std::size_t j = i + 1; j < all.size() && !found; ++j)
                {
                    found = intersect(all[i], all[j], commonPoint);
                }
            }
            if (!found && all.size() == 1 && !soft.empty())
            {
                const auto& line = all.front();
                const double length2 = geometry::math::lengthSquared(line.direction);
                if (length2 > kConstraintEpsilon * kConstraintEpsilon)
                {
                    const auto target = soft.front().target;
                    double parameter = geometry::math::dot(geometry::math::subtract(target, line.origin),
                                                           line.direction) / length2;
                    if (!line.ray || parameter >= 0.0)
                    {
                        commonPoint = geometry::math::add(line.origin,
                                                          geometry::math::multiply(line.direction, parameter));
                        found = true;
                    }
                }
            }
            if (!found)
            {
                commonPoint = {selected.result.point.position.x, selected.result.point.position.y};
                found = std::all_of(all.begin(), all.end(), [&](const auto& c) { return satisfies(commonPoint, c); });
            }
            if (!found || !std::all_of(all.begin(), all.end(), [&](const auto& c)
            {
                return satisfies(commonPoint, c);
            }))
            {
                return false;
            }
            return std::all_of(soft.begin(), soft.end(), [&](const auto& c)
            {
                return geometry::math::distance(commonPoint, c.target) <= c.maxDisplacement + kConstraintEpsilon;
            });
        }

        void appendCandidateSnaps(SnapResult& result, const SnapResult& source)
        {
            if (result.pointSnap.kind == PointSnapTypes::None)
            {
                result.pointSnap = source.pointSnap;
            }
            if (result.directionSnap.kind == DirectionSnapTypes::None)
            {
                result.directionSnap = source.directionSnap;
            }
        }
    }

    std::optional<SnapCandidate> selectCandidate(
        std::vector<SnapCandidate> candidates, const render::Camera2D&)
    {
        candidates.erase(std::remove_if(candidates.begin(), candidates.end(), [](const SnapCandidate& candidate)
        {
            return candidate.result.empty || !std::isfinite(candidate.distancePixels) ||
                candidate.distancePixels < 0.0 || !std::isfinite(candidate.result.point.position.x) ||
                !std::isfinite(candidate.result.point.position.y);
        }), candidates.end());
        if (candidates.empty())
        {
            return std::nullopt;
        }

        std::stable_sort(candidates.begin(), candidates.end(), [](const auto& a, const auto& b)
        {
            const bool aPoint = a.result.pointSnap.kind != PointSnapTypes::None;
            const bool bPoint = b.result.pointSnap.kind != PointSnapTypes::None;
            if (aPoint != bPoint)
            {
                return aPoint;
            }
            // Resolve Tangent vs H/V consistently for both public DirectionSnap
            // and RaysSnap. This tie-break is intentionally stronger than the
            // collector's numeric priorities.
            const auto directionRank = [](const SnapCandidate& candidate)
            {
                if (isTangentCandidate(candidate))
                {
                    return 2;
                }
                if (isHorizontalVerticalCandidate(candidate))
                {
                    return 1;
                }
                return 0;
            };
            const int aDirectionRank = directionRank(a);
            const int bDirectionRank = directionRank(b);
            if (aDirectionRank != bDirectionRank)
            {
                return aDirectionRank > bDirectionRank;
            }
            if (a.priority != b.priority)
            {
                return a.priority > b.priority;
            }
            return a.distancePixels < b.distancePixels;
        });

        SnapCandidate selected = candidates.front();
        for (std::size_t i = 1; i < candidates.size(); ++i)
        {
            const auto& candidate = candidates[i];

            // A tangent must win over H/V in both Direction and Rays. Do not feed
            // the two constraints to solveCommonPoint: when they share an origin,
            // their mathematical intersection is that origin, collapsing the
            // tangent. Keep the tangent candidate and its immutable direction.
            if (tangentBeatsHorizontalVertical(selected, candidate))
            {
                continue;
            }
            if (tangentBeatsHorizontalVertical(candidate, selected))
            {
                const bool selectedHasPoint = selected.result.pointSnap.kind != PointSnapTypes::None;
                const bool candidateHasPoint = candidate.result.pointSnap.kind != PointSnapTypes::None;
                if (!selectedHasPoint && !candidateHasPoint)
                {
                    selected = candidate;
                }
                continue;
            }

            geometry::Vec2 commonPoint{};
            if (!solveCommonPoint(selected, candidate, commonPoint))
            {
                continue;
            }
            selected.result.point.position = commonPoint;
            appendCandidateSnaps(selected.result, candidate.result);
            for (const auto& constraint : candidate.directionalConstraints)
            {
                selected.directionalConstraints.push_back(constraint);
            }
            selected.softPositionConstraints.insert(selected.softPositionConstraints.end(),
                                                    candidate.softPositionConstraints.begin(),
                                                    candidate.softPositionConstraints.end());
            for (const auto& ray : candidate.participatingRays)
            {
                const bool duplicate = std::any_of(selected.participatingRays.begin(), selected.participatingRays.end(),
                                                   [&](const auto& existing)
                                                   {
                                                       return existing.sourceObject == ray.sourceObject &&
                                                           existing.type == ray.type &&
                                                           geometry::math::distance(existing.ray.start, ray.ray.start)
                                                           <= kConstraintEpsilon &&
                                                           geometry::math::distance(existing.ray.end, ray.ray.end) <=
                                                           kConstraintEpsilon;
                                                   });
                if (!duplicate && selected.participatingRays.size() < 2)
                {
                    selected.participatingRays.push_back(ray);
                }
            }
        }
        return selected;
    }
} // namespace snap::resolution
