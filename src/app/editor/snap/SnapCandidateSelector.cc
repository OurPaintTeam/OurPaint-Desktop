#include "SnapCandidateSelector.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <type_traits>

#include "SnapPolicy.h"
#include "algorithms/NurbsGeometry.h"
#include "geometry/intersections/IntersectionDispatcher.h"
#include "geometry/primitives/ArcAlgorithms.h"
#include "geometry/primitives/SegmentAlgorithms.h"
#include "geometry/primitives/VectorMath.h"

namespace snap::resolution {
namespace {
struct LineConstraint {
    geometry::Vec2 origin;
    geometry::Vec2 direction;
    bool ray;
};


std::vector<LineConstraint> constraintsOf(const SnapCandidate& candidate) {
    std::vector<LineConstraint> result;
    result.reserve(candidate.directionalConstraints.size() + candidate.participatingRays.size());
    for (const auto& constraint : candidate.directionalConstraints) {
        result.push_back({constraint.origin, constraint.direction, constraint.ray});
    }
    for (const auto& ray : candidate.participatingRays) {
        result.push_back({ray.ray.start, geometry::math::subtract(ray.ray.end, ray.ray.start), true});
    }
    return result;
}


bool satisfies(const geometry::Vec2 point, const LineConstraint& line, double epsilon) {
    const double length2 = geometry::math::lengthSquared(line.direction);
    if (!std::isfinite(length2) || length2 <= epsilon * epsilon) {
        return false;
    }
    const auto offset = geometry::math::subtract(point, line.origin);
    const double parameter = geometry::math::dot(offset, line.direction) / length2;
    const auto projected = geometry::math::add(line.origin, geometry::math::multiply(line.direction, parameter));
    const bool validRayParameter = !line.ray || parameter >= -epsilon;
    return validRayParameter && geometry::math::distance(point, projected) <= epsilon;
}


bool pointOnGeometry(const geometry::Vec2& point, const core::sketch::SketchGeometry& geometryValue, double epsilon) {
    return std::visit(
        [&](const auto& value) -> bool {
            using T = std::decay_t<decltype(value)>;

            if constexpr (std::is_same_v<T, core::sketch::Point2>) {
                return geometry::math::distance(point, value.position) <= epsilon;
            } else if constexpr (std::is_same_v<T, core::sketch::Line2>) {
                const auto projection = geometry::primitives::projectPointToLine(point, value);
                return projection && projection->parameter >= -epsilon && projection->parameter <= 1.0 + epsilon &&
                       geometry::math::distance(projection->point, point) <= epsilon;
            } else if constexpr (std::is_same_v<T, core::sketch::Circle2>) {
                return std::abs(geometry::math::distance(point, value.center) - value.radius) <= epsilon;
            } else if constexpr (std::is_same_v<T, core::sketch::Arc2>) {
                return geometry::primitives::isPointOnArc(point, value, epsilon, epsilon);
            } else if constexpr (std::is_same_v<T, core::sketch::NurbsCurve2>) {
                const auto closest = util::nurbs::closestPoint(point, value);
                return closest && geometry::math::distance(*closest, point) <= epsilon;
            } else {
                static_assert(sizeof(T) == 0, "Unhandled SketchGeometry alternative in pointOnGeometry");
                return false;
            }
        },
        geometryValue);
}


std::vector<geometry::Vec2> intersectionsWithGeometry(const LineConstraint& constraint, const core::sketch::SketchGeometry& geometryValue, double epsilon) {
    std::vector<geometry::Vec2> points;
    const double directionLengthSquared = geometry::math::lengthSquared(constraint.direction);
    if (!std::isfinite(directionLengthSquared) || directionLengthSquared <= epsilon * epsilon) {
        return points;
    }

    const geometry::Line2 supportLine{constraint.origin, geometry::math::add(constraint.origin, constraint.direction)};
    std::visit(
        [&](const auto& value) {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<T, core::sketch::Line2>) {
                const auto hit = geometry::intersections::intersectLines(supportLine, value, false);
                if (hit) {
                    const auto bodyProjection = geometry::primitives::projectPointToLine(hit->point, value);
                    if (bodyProjection && bodyProjection->parameter >= -epsilon && bodyProjection->parameter <= 1.0 + epsilon &&
                        geometry::math::distance(bodyProjection->point, hit->point) <= epsilon) {
                        points.push_back(hit->point);
                    }
                }
            } else if constexpr (std::is_same_v<T, core::sketch::Circle2> || std::is_same_v<T, core::sketch::Arc2>) {
                geometry::IntersectionOptions options;
                options.lineAsSegment = false;
                const auto intersections = geometry::intersections::intersect(supportLine, value, options);
                for (const auto& intersection : intersections) {
                    points.push_back(intersection.position);
                }
            } else if constexpr (std::is_same_v<T, core::sketch::NurbsCurve2>) {
                const auto samples = util::nurbs::adaptiveSamples(value, std::max(epsilon * 8.0, 1e-6), 10);
                for (std::size_t i = 0; i + 1 < samples.size(); ++i) {
                    const core::sketch::Line2 segment{samples[i].point, samples[i + 1].point};
                    const auto hit = geometry::intersections::intersectLines(supportLine, segment, false);
                    if (hit) {
                        const auto refined = util::nurbs::closestPoint(hit->point, value);
                        if (refined) {
                            const auto supportProjection = geometry::primitives::projectPointToLine(*refined, supportLine);
                            if (supportProjection && geometry::math::distance(supportProjection->point, *refined) <= epsilon) {
                                points.push_back(*refined);
                            }
                        }
                        continue;
                    }

                    // A tangent contact may not cross the segment chord. Use
                    // near-line samples only as seeds, then validate on the
                    // actual NURBS evaluator at the solver tolerance.
                    const geometry::Vec2 midpoint = geometry::math::multiply(
                        geometry::math::add(segment.start, segment.end), 0.5);
                    const geometry::Vec2 seeds[] = {segment.start, midpoint, segment.end};
                    double bestDistance = std::numeric_limits<double>::infinity();
                    geometry::Vec2 bestSeed = midpoint;
                    for (const auto& seed : seeds) {
                        const auto projection = geometry::primitives::projectPointToLine(seed, supportLine);
                        if (!projection) {
                            continue;
                        }
                        const double distance = geometry::math::distance(seed, projection->point);
                        if (distance < bestDistance) {
                            bestDistance = distance;
                            bestSeed = seed;
                        }
                    }
                    if (bestDistance > std::max(epsilon * 64.0, 1e-6)) {
                        continue;
                    }
                    const auto refined = util::nurbs::closestPoint(bestSeed, value);
                    if (!refined) {
                        continue;
                    }
                    const auto supportProjection = geometry::primitives::projectPointToLine(*refined, supportLine);
                    if (supportProjection && geometry::math::distance(supportProjection->point, *refined) <= epsilon) {
                        points.push_back(*refined);
                    }
                }
            }
        },
        geometryValue);

    points.erase(std::remove_if(points.begin(), points.end(),
                                [&](const auto& point) {
                                    const double parameter =
                                        geometry::math::dot(geometry::math::subtract(point, constraint.origin), constraint.direction) / directionLengthSquared;
                                    return !geometry::math::isFinite(point) || (constraint.ray && parameter < -epsilon);
                                }),
                 points.end());
    return points;
}


bool intersect(const LineConstraint& a, const LineConstraint& b, geometry::Vec2& point, double epsilon) {
    const double denominator = geometry::math::cross(a.direction, b.direction);
    const auto delta = geometry::math::subtract(b.origin, a.origin);
    if (std::abs(denominator) <= epsilon) {
        // Collinear constraints share infinitely many points. Keep the current
        // candidate point if it lies on both; otherwise they cannot merge here.
        return false;
    }
    const double ta = geometry::math::cross(delta, b.direction) / denominator;
    const double tb = geometry::math::cross(delta, a.direction) / denominator;
    point = geometry::math::add(a.origin, geometry::math::multiply(a.direction, ta));
    if ((a.ray && ta < -epsilon) || (b.ray && tb < -epsilon)) {
        return false;
    }
    return geometry::math::isFinite(point);
}


SnapConstraintClass constraintClassOf(const SnapCandidate& candidate) {
    if (!candidate.softPositionConstraints.empty() || candidate.result.pointSnap.kind == PointSnapTypes::Tangent) {
        return SnapConstraintClass::Soft;
    }
    if (candidate.result.pointSnap.kind != PointSnapTypes::None) {
        return SnapConstraintClass::Hard;
    }
    if (!candidate.participatingRays.empty()) {
        return SnapConstraintClass::Directional;
    }
    return SnapConstraintClass::Directional;
}


bool solveCommonPoint(const SnapCandidate& selected, const SnapCandidate& candidate, geometry::Vec2& commonPoint, const SnapPolicy& policy) {
    const double epsilon = policy.tolerances.worldGeometryEpsilon;
    if (!policy.allowsCombination(constraintClassOf(selected), constraintClassOf(candidate))) {
        return false;
    }
    const auto firstConstraints = constraintsOf(selected);
    const auto secondConstraints = constraintsOf(candidate);
    std::vector<SoftPositionConstraint> soft = selected.softPositionConstraints;
    soft.insert(soft.end(), candidate.softPositionConstraints.begin(), candidate.softPositionConstraints.end());
    std::vector<LineConstraint> all = firstConstraints;
    all.insert(all.end(), secondConstraints.begin(), secondConstraints.end());

    const bool firstHard = selected.result.pointSnap.kind != PointSnapTypes::None && selected.softPositionConstraints.empty();
    const bool secondHard = candidate.result.pointSnap.kind != PointSnapTypes::None && candidate.softPositionConstraints.empty();
    if (firstHard || secondHard) {
        // A non-directional, non-hard candidate is not silently treated as a
        // movable body: it needs an explicit SOFT constraint model/tolerance.
        if (all.empty() && firstHard != secondHard) {
            return false;
        }
        commonPoint = firstHard
                          ? geometry::Vec2{selected.result.point.position.x, selected.result.point.position.y}
                          : geometry::Vec2{candidate.result.point.position.x, candidate.result.point.position.y};
        if (firstHard && secondHard) {
            const geometry::Vec2 other{candidate.result.point.position.x, candidate.result.point.position.y};
            if (geometry::math::distance(commonPoint, other) > epsilon) {
                return false;
            }
        }
        if (!std::all_of(all.begin(), all.end(), [&](const auto& c) {
            return satisfies(commonPoint, c, epsilon);
        })) {
            return false;
        }
        return std::all_of(soft.begin(), soft.end(), [&](const auto& c) {
            return geometry::math::distance(commonPoint, c.target) <= c.maxDisplacement + policy.tolerances.worldGeometryEpsilon;
        });
    }

    if (!soft.empty()) {
        if (all.empty() || std::any_of(soft.begin(), soft.end(), [](const auto& constraint) {
            return !constraint.geometry.has_value();
        })) {
            return false;
        }

        bool foundSoftPoint = false;
        double bestSoftDistance = std::numeric_limits<double>::infinity();
        for (const auto& directional : all) {
            for (const auto& softConstraint : soft) {
                const auto intersections = intersectionsWithGeometry(directional, *softConstraint.geometry, epsilon);
                for (const auto& candidatePoint : intersections) {
                    const bool satisfiesDirections =
                        std::all_of(all.begin(), all.end(), [&](const auto& constraint) {
                            return satisfies(candidatePoint, constraint, epsilon);
                        });
                    if (!satisfiesDirections) {
                        continue;
                    }

                    const bool satisfiesSoft = std::all_of(soft.begin(), soft.end(), [&](const auto& constraint) {
                        return pointOnGeometry(candidatePoint, *constraint.geometry, epsilon) &&
                               geometry::math::distance(candidatePoint, constraint.target) <= constraint.maxDisplacement + epsilon;
                    });
                    if (!satisfiesSoft) {
                        continue;
                    }

                    double score = 0.0;
                    for (const auto& constraint : soft) {
                        score += geometry::math::distance(candidatePoint, constraint.target);
                    }
                    if (!foundSoftPoint || score < bestSoftDistance) {
                        foundSoftPoint = true;
                        bestSoftDistance = score;
                        commonPoint = candidatePoint;
                    }
                }
            }
        }
        return foundSoftPoint;
    }

    if (all.empty()) {
        commonPoint = {selected.result.point.position.x, selected.result.point.position.y};
        const geometry::Vec2 other{candidate.result.point.position.x, candidate.result.point.position.y};
        return geometry::math::distance(commonPoint, other) <= policy.tolerances.worldGeometryEpsilon;
    }

    // Find a common point from the first non-parallel pair, then validate every
    // constraint. This handles any number of simultaneously collected guides.
    bool found = false;
    for (std::size_t i = 0; i < all.size() && !found; ++i) {
        for (std::size_t j = i + 1; j < all.size() && !found; ++j) {
            found = intersect(all[i], all[j], commonPoint, epsilon);
        }
    }
    if (!found) {
        commonPoint = {selected.result.point.position.x, selected.result.point.position.y};
        found = std::all_of(all.begin(), all.end(), [&](const auto& c) {
            return satisfies(commonPoint, c, epsilon);
        });
    }
    if (!found || !std::all_of(all.begin(), all.end(), [&](const auto& c) {
        return satisfies(commonPoint, c, epsilon);
    })) {
        return false;
    }
    return std::all_of(soft.begin(), soft.end(), [&](const auto& c) {
        return geometry::math::distance(commonPoint, c.target) <= c.maxDisplacement + policy.tolerances.worldGeometryEpsilon;
    });
}


void appendCandidateSnaps(SnapResult& result, const SnapResult& source) {
    if (result.pointSnap.kind == PointSnapTypes::None) {
        result.pointSnap = source.pointSnap;
    }
    if (result.directionSnap.kind == DirectionSnapTypes::None) {
        result.directionSnap = source.directionSnap;
    }
}


enum class Mechanism { Point, Direction, Rays };


bool betterCandidate(const SnapCandidate& a, const SnapCandidate& b) {
    // DirectionSnap first compares the source group (cursor, start point,
    // active objects), then the relation type, as specified by the docs.
    // Other mechanisms leave sourcePriority at zero and fall back to priority.
    if (a.sourcePriority != b.sourcePriority) {
        return a.sourcePriority > b.sourcePriority;
    }
    if (a.priority != b.priority) {
        return a.priority > b.priority;
    }
    return a.distancePixels < b.distancePixels;
}


bool sameDirectedLine(const DirectionalConstraint& direction, const RaySnap& ray, double epsilon) {
    const geometry::Vec2 rayDirection = geometry::math::subtract(ray.ray.end, ray.ray.start);
    const double scale = geometry::math::length(direction.direction) * geometry::math::length(rayDirection);
    if (scale <= epsilon * epsilon || geometry::math::distance(direction.origin, ray.ray.start) > epsilon) {
        return false;
    }
    return geometry::math::dot(direction.direction, rayDirection) > 0.0 &&
           std::abs(geometry::math::cross(direction.direction, rayDirection)) <= epsilon * scale;
}


void removeDuplicateDirectionalRays(SnapCandidate& candidate, const SnapPolicy& policy) {
    if (candidate.exactRayIntersection || candidate.directionalConstraints.empty() || candidate.participatingRays.empty()) {
        return;
    }
    auto& rays = candidate.participatingRays;
    for (auto ray = rays.begin(); ray != rays.end();) {
        const auto duplicate = std::find_if(candidate.directionalConstraints.begin(), candidate.directionalConstraints.end(),
                                            [&](const auto& direction) {
                                                return sameDirectedLine(direction, *ray, policy.tolerances.rayCollinearityEpsilon);
                                            });
        if (duplicate == candidate.directionalConstraints.end()) {
            ++ray;
            continue;
        }

        // A continuation ray is the more specific result when it exactly
        // duplicates Parallel. For every other duplicate, DirectionSnap wins.
        if (candidate.result.directionSnap.kind == DirectionSnapTypes::Parallel && ray->type == TypeRays::ContinuationRay) {
            candidate.result.directionSnap = DirectionSnap{};
            candidate.directionalConstraints.erase(duplicate);
            ++ray;
        } else {
            ray = rays.erase(ray);
        }
    }
}


void appendMetadata(SnapCandidate& target, const SnapCandidate& source, const SnapPolicy& policy) {
    appendCandidateSnaps(target.result, source.result);
    target.directionalConstraints.insert(target.directionalConstraints.end(), source.directionalConstraints.begin(), source.directionalConstraints.end());
    target.softPositionConstraints.insert(target.softPositionConstraints.end(), source.softPositionConstraints.begin(), source.softPositionConstraints.end());
    for (const auto& ray : source.participatingRays) {
        const bool duplicate = std::any_of(target.participatingRays.begin(), target.participatingRays.end(), [&](const auto& existing) {
            const geometry::Vec2 existingDirection = geometry::math::subtract(existing.ray.end, existing.ray.start);
            const geometry::Vec2 rayDirection = geometry::math::subtract(ray.ray.end, ray.ray.start);
            const double scale = geometry::math::length(existingDirection) * geometry::math::length(rayDirection);
            const bool sameSourceDirection = existing.sourceObject == ray.sourceObject &&
                                             geometry::math::distance(existing.ray.start, ray.ray.start) <= policy.tolerances.worldGeometryEpsilon &&
                                             scale > policy.tolerances.directionVectorEpsilon &&
                                             std::abs(geometry::math::cross(existingDirection, rayDirection)) <=
                                             policy.tolerances.rayCollinearityEpsilon * scale;
            return sameSourceDirection;
        });
        if (!duplicate && target.participatingRays.size() < 2) {
            target.participatingRays.push_back(ray);
        }
    }
    target.exactRayIntersection = target.exactRayIntersection || source.exactRayIntersection;
    removeDuplicateDirectionalRays(target, policy);
}


bool mergeCandidates(const SnapCandidate& first, const SnapCandidate& second, SnapCandidate& merged, const SnapPolicy& policy) {
    SnapCandidate normalizedFirst = first;
    SnapCandidate normalizedSecond = second;

    auto resolveDirectionRayDuplicate = [&](SnapCandidate& directionCandidate, SnapCandidate& rayCandidate) -> bool {
        if (directionCandidate.result.directionSnap.kind == DirectionSnapTypes::None || directionCandidate.directionalConstraints.empty() ||
            rayCandidate.participatingRays.empty()) {
            return false;
        }

        for (std::size_t rayIndex = 0; rayIndex < rayCandidate.participatingRays.size(); ++rayIndex) {
            const auto& ray = rayCandidate.participatingRays[rayIndex];
            auto direction = std::find_if(directionCandidate.directionalConstraints.begin(), directionCandidate.directionalConstraints.end(),
                                          [&](const auto& constraint) {
                                              return sameDirectedLine(constraint, ray, policy.tolerances.rayCollinearityEpsilon);
                                          });
            if (direction == directionCandidate.directionalConstraints.end()) {
                continue;
            }

            if (directionCandidate.result.directionSnap.kind == DirectionSnapTypes::Parallel && ray.type == TypeRays::ContinuationRay) {
                // Explicit exception: continuation is retained instead of a
                // coincident Parallel result.
                directionCandidate.result.directionSnap = DirectionSnap{};
                directionCandidate.directionalConstraints.erase(direction);
            } else if (rayCandidate.exactRayIntersection) {
                // Both guides describe the selected intersection, even if a
                // direction constraint happens to describe one of them.
                continue;
            } else {
                // Normally the DirectionSnap is retained and only its
                // duplicate ray is discarded. Continue checking any second ray.
                rayCandidate.participatingRays.erase(rayCandidate.participatingRays.begin() + rayIndex);
            }
            return true;
        }
        return false;
    };

    bool duplicateHandled = resolveDirectionRayDuplicate(normalizedFirst, normalizedSecond);
    if (!duplicateHandled) {
        duplicateHandled = resolveDirectionRayDuplicate(normalizedSecond, normalizedFirst);
    }

    if (duplicateHandled && normalizedFirst.participatingRays.empty() && normalizedSecond.participatingRays.empty() &&
        normalizedFirst.directionalConstraints.empty() && normalizedSecond.directionalConstraints.empty()) {
        merged = normalizedFirst;
        appendCandidateSnaps(merged.result, normalizedSecond.result);
        merged.result.empty = false;
        return true;
    }

    geometry::Vec2 commonPoint{};
    if (!solveCommonPoint(normalizedFirst, normalizedSecond, commonPoint, policy)) {
        return false;
    }
    merged = normalizedFirst;
    merged.result.point.position = commonPoint;
    merged.result.empty = false;
    appendMetadata(merged, normalizedSecond, policy);
    return true;
}


std::optional<SnapCandidate> bestOf(std::vector<SnapCandidate>& values) {
    if (values.empty()) {
        return std::nullopt;
    }
    return *std::max_element(values.begin(), values.end(), [](const auto& a, const auto& b) {
        return betterCandidate(b, a);
    });
}


int mechanismWeight(Mechanism mechanism) {
    switch (mechanism) {
        case Mechanism::Point:
            return snapMechanismWeight(SnapMechanism::Point);
        case Mechanism::Direction:
            return snapMechanismWeight(SnapMechanism::Direction);
        case Mechanism::Rays:
            return snapMechanismWeight(SnapMechanism::Rays);
    }
    return 0;
}
} // namespace

std::optional<SnapCandidate> selectCandidate(std::vector<SnapCandidate> candidates, const SnapPolicy& policy) {
    std::vector<SnapCandidate> pointCandidates;
    std::vector<SnapCandidate> directionCandidates;
    std::vector<SnapCandidate> rayCandidates;

    for (const auto& candidate : candidates) {
        if (candidate.result.empty || !std::isfinite(candidate.distancePixels) || candidate.distancePixels < 0.0 ||
            !std::isfinite(candidate.result.point.position.x) || !std::isfinite(candidate.result.point.position.y)) {
            continue;
        }

        if (candidate.result.pointSnap.kind != PointSnapTypes::None) {
            SnapCandidate point = candidate;
            point.result.directionSnap = DirectionSnap{};
            point.directionalConstraints.clear();
            point.participatingRays.clear();
            point.exactRayIntersection = false;
            point.priority = pointSnapPriority(point.result.pointSnap.kind);
            point.sourcePriority = 0;
            pointCandidates.push_back(std::move(point));
        }

        if (candidate.result.directionSnap.kind != DirectionSnapTypes::None ||
            (!candidate.directionalConstraints.empty() && candidate.result.pointSnap.kind == PointSnapTypes::None)) {
            SnapCandidate direction = candidate;
            direction.result.pointSnap = PointSnap{};
            direction.softPositionConstraints.clear();
            if (direction.directionalConstraints.empty() && !direction.participatingRays.empty()) {
                const auto& ray = direction.participatingRays.front().ray;
                direction.directionalConstraints.push_back({ray.start, geometry::math::subtract(ray.end, ray.start), true});
            }
            direction.participatingRays.clear();
            direction.exactRayIntersection = false;
            direction.priority =
                direction.result.directionSnap.kind != DirectionSnapTypes::None
                    ? directionSnapPriority(direction.result.directionSnap.kind)
                    : 0;
            directionCandidates.push_back(std::move(direction));
        }

        if (!candidate.participatingRays.empty()) {
            SnapCandidate rays = candidate;
            rays.result.pointSnap = PointSnap{};
            rays.result.directionSnap = DirectionSnap{};
            rays.directionalConstraints.clear();
            rays.softPositionConstraints.clear();
            rays.priority = 0;
            rays.sourcePriority = 0;
            for (const auto& ray : rays.participatingRays) {
                rays.priority = std::max(rays.priority, raysSnapPriority(ray.type));
            }
            // The type priority is recalculated here, so restore the exact-event bonus.
            if (rays.exactRayIntersection) {
                ++rays.priority;
            }
            rayCandidates.push_back(std::move(rays));
        }
    }

    auto bestPoint = bestOf(pointCandidates);
    auto bestDirection = bestOf(directionCandidates);
    auto bestRays = bestOf(rayCandidates);

    // A single mechanism result is selected independently within its own
    // category. No numeric type priority is compared across categories.
    struct Choice {
        Mechanism mechanism;
        SnapCandidate candidate;
    };
    std::vector<Choice> choices;
    if (bestPoint) {
        choices.push_back({Mechanism::Point, *bestPoint});
    }
    if (bestDirection) {
        choices.push_back({Mechanism::Direction, *bestDirection});
    }
    if (bestRays) {
        choices.push_back({Mechanism::Rays, *bestRays});
    }
    if (choices.empty()) {
        return std::nullopt;
    }

    if (choices.size() == 3) {
        SnapCandidate firstTwo;
        if (mergeCandidates(choices[0].candidate, choices[1].candidate, firstTwo, policy)) {
            SnapCandidate allThree;
            if (mergeCandidates(firstTwo, choices[2].candidate, allThree, policy)) {
                return allThree;
            }
        }
    }

    // If the three-way solution fails, evaluate every permitted pair first;
    // geometry is checked before the inter-mechanism weights are compared.
    std::optional<SnapCandidate> bestPair;
    int bestPairWeight = -1;
    for (std::size_t i = 0; i < choices.size(); ++i) {
        for (std::size_t j = i + 1; j < choices.size(); ++j) {
            SnapCandidate pair;
            if (!mergeCandidates(choices[i].candidate, choices[j].candidate, pair, policy)) {
                continue;
            }
            const int weight = mechanismWeight(choices[i].mechanism) + mechanismWeight(choices[j].mechanism);
            if (weight > bestPairWeight) {
                bestPairWeight = weight;
                bestPair = std::move(pair);
            }
        }
    }
    if (bestPair) {
        return bestPair;
    }

    // No compatible pair: choose the single mechanism with the highest
    // documented inter-mechanism weight (Direction > Point > Rays).
    const auto bestSingle = std::max_element(choices.begin(), choices.end(),
                                             [](const Choice& a, const Choice& b) {
                                                 return mechanismWeight(a.mechanism) < mechanismWeight(b.mechanism);
                                             });
    return bestSingle->candidate;
}
} // namespace snap::resolution