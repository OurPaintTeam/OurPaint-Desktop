#include "SnapSystem.h"

#include <algorithm>
#include <iterator>
#include <utility>
#include <vector>

#include "SnapCandidate.h"
#include "SketchProjection.h"
#include "Picker.h"
#include "RayEventResolver.h"
#include "SnapCandidateSelector.h"
#include "SnapPolicy.h"
#include "algorithms/Alignment.h"
#include "algorithms/CameraMetrics.h"
#include "algorithms/Coincident.h"
#include "algorithms/Direction.h"
#include "algorithms/GeometryRefUtils.h"
#include "algorithms/Intersection.h"
#include "algorithms/Midpoint.h"
#include "algorithms/SnapObjectUtils.h"
#include "algorithms/Tangent.h"
#include "geometry/primitives/VectorMath.h"
#include "sketch/Sketch.h"

namespace snap {
namespace {
using CandidateList = std::vector<SnapCandidate>;
using CoincidentSource = std::pair<core::sketch::EntityId, geometry::Vec2>;


void appendCandidates(CandidateList& target,
                      CandidateList source) {
    target.insert(target.end(),
                  std::make_move_iterator(source.begin()),
                  std::make_move_iterator(source.end()));
}


CandidateList collectCandidates(
    const SnapRequest& request,
    const core::sketch::Sketch& sketch,
    const app::SketchProjection& camera,
    const SnapPolicy& policy,
    const std::optional<core::sketch::GeometryRef>& pickedObject) {
    CandidateList candidates;

    if (policy.hasPointSnap()) {
        appendCandidates(candidates,
                         collectors::coincident::collect(request,
                                                         sketch,
                                                         camera,
                                                         pickedObject));
    }
    if (policy.allows(PointSnapTypes::Midpoint)) {
        appendCandidates(candidates,
                         collectors::midpoint::collect(request,
                                                       sketch,
                                                       camera));
    }
    if (policy.allows(PointSnapTypes::Intersection)) {
        appendCandidates(candidates,
                         collectors::intersection::collect(request,
                                                           sketch,
                                                           camera,
                                                           pickedObject));
    }
    if (policy.allows(TypeRays::HorizontalRay) || policy.allows(TypeRays::VerticalRay) ||
        policy.allows(TypeRays::PerpendicularRay) || policy.allows(TypeRays::ContinuationRay)) {
        appendCandidates(candidates,
                         collectors::alignment::collect(request,
                                                        sketch,
                                                        camera));
    }
    if (policy.hasDirectionSnap()) {
        appendCandidates(candidates,
                         collectors::direction::collect(request,
                                                        sketch,
                                                        camera,
                                                        pickedObject));
    }
    if (policy.allows(PointSnapTypes::Tangent) || policy.allows(TypeRays::TangentRay) ||
        policy.allows(TypeRays::CircleCenterRay)) {
        appendCandidates(candidates,
                         collectors::tangent::collect(request,
                                                      sketch,
                                                      camera));
    }

    return candidates;
}


bool isMinimumLineEnd(
    const SnapRequest& request,
    const std::optional<geometry::Vec2>& constructionStart,
    const geometry::Vec2& candidatePoint,
    const SnapPolicy& policy,
    const app::SketchProjection& camera) {
    return request.primitive == PrimitiveType::Line && request.drawState == DrawState::End &&
           constructionStart.has_value() &&
           util::distancePixels(camera,
                                *constructionStart,
                                candidatePoint) <= policy.tolerances.minimumLineEndPixels;
}


void removeRedundantRaySources(
    CandidateList& candidates,
    const SnapRequest& request,
    const std::optional<geometry::Vec2>& constructionStart,
    const SnapPolicy& policy,
    const app::SketchProjection& camera) {
    std::vector<CoincidentSource> coincidentSources;
    for (const auto& candidate : candidates) {
        if (candidate.result.pointSnap.kind != PointSnapTypes::None) {
            coincidentSources.emplace_back(
                candidate.result.pointSnap.firstObject.entity,
                util::toVec(candidate.result.point));
        }
    }

    candidates.erase(
        std::remove_if(candidates.begin(),
                       candidates.end(),
                       [&](SnapCandidate& candidate) {
                           auto& rays = candidate.participatingRays;
                           rays.erase(
                               std::remove_if(rays.begin(),
                                              rays.end(),
                                              [&](const RaySnap& ray) {
                                                  return std::any_of(coincidentSources.
                                                                     begin(),
                                                                     coincidentSources.end(),
                                                                     [&](const CoincidentSource&
                                                                     source) {
                                                                         return source.first == ray.
                                                                                sourceObject.entity
                                                                                &&
                                                                                geometry::math::distance(source
                                                                                                         .second,
                                                                                                         ray.ray.
                                                                                                         start) <=
                                                                                policy.tolerances.
                                                                                worldGeometryEpsilon;
                                                                     });
                                              }),
                               rays.end());

                           const geometry::Vec2 candidatePoint =
                               util::toVec(candidate.result.point);
                           return isMinimumLineEnd(request,
                                                   constructionStart,
                                                   candidatePoint,
                                                   policy,
                                                   camera) ||
                                  (candidate.result.pointSnap.kind == PointSnapTypes::None &&
                                   candidate.result.directionSnap.kind == DirectionSnapTypes::None &&
                                   candidate.directionalConstraints.empty() && candidate.
                                   participatingRays.empty());
                       }),
        candidates.end());
}


void endDisplayedRayAt(RaySnap& raySnap, geometry::Vec2 resultPoint, const SnapPolicy& policy) {
    if (raySnap.type == TypeRays::None) {
        return;
    }
    const auto source = raySnap.ray.start;
    const auto direction = geometry::math::subtract(raySnap.ray.end, source);
    const auto length = geometry::math::length(direction);
    if (length <= policy.tolerances.directionVectorEpsilon) {
        return;
    }
    const auto unitDirection = geometry::math::multiply(direction, 1.0 / length);
    const auto parameter = std::max(0.0, geometry::math::dot(geometry::math::subtract(resultPoint, source), unitDirection));
    raySnap.ray.end = geometry::math::add(source, geometry::math::multiply(unitDirection, parameter));
}


void prepareDisplayedRays(SnapCandidate& candidate, const SnapPolicy& policy) {
    const auto& rays = candidate.participatingRays;
    auto& output = candidate.result.raysSnap;
    if (!rays.empty()) {
        output.firstRaySnap = rays[0];
    }
    if (rays.size() > 1) {
        output.secondRaySnap = rays[1];
    }
    const auto resultPoint = util::toVec(candidate.result.point);
    endDisplayedRayAt(output.firstRaySnap, resultPoint, policy);
    endDisplayedRayAt(output.secondRaySnap, resultPoint, policy);
}


std::optional<SnapCandidate> snapForDrawing(
    const SnapRequest& request,
    const core::sketch::Sketch& sketch,
    const app::SketchProjection& camera,
    const Picker& picker) {
    const auto constructionStart = constructionStartPoint(request);
    const SnapPolicy policy = snapPolicyFor(request.primitive,
                                            request.drawState);
    if (policy.empty()) {
        return std::nullopt;
    }

    const auto screen = camera.sketchToScreen({request.cursor.x, request.cursor.y});
    if (!screen) {
        return std::nullopt;
    }
    std::optional<core::sketch::GeometryRef> pickedObject;
    if (const auto picked = picker.pickGeometryAtScreenLogical(screen->x, screen->y)) {
        pickedObject = picked->ref;
    }

    CandidateList candidates = collectCandidates(request,
                                                 sketch,
                                                 camera,
                                                 policy,
                                                 pickedObject);
    removeRedundantRaySources(candidates,
                              request,
                              constructionStart,
                              policy,
                              camera);

    resolution::resolveRayEvents(candidates,
                                 request,
                                 camera,
                                 policy);
    auto selected = resolution::selectCandidate(std::move(candidates),
                                                policy);
    if (!selected || isMinimumLineEnd(request,
                                      constructionStart,
                                      util::toVec(selected->result.point),
                                      policy,
                                      camera)) {
        return std::nullopt;
    }

    prepareDisplayedRays(*selected, policy);
    return selected;
}


std::optional<SnapCandidate> snapForMove(
    const SnapRequest& request, const core::sketch::Sketch& sketch, const app::SketchProjection& projection) {
    if (request.primitive != PrimitiveType::Point) {
        return std::nullopt;
    }
    const auto elements = sketch.pointElements();
    if (!elements) {
        return std::nullopt;
    }

    std::optional<SnapCandidate> closest;
    for (const auto& element : elements.value()) {
        const auto kind = util::pointSnapTypeForRef(element.ref);
        if (kind == PointSnapTypes::None || util::isForbidden(element.ref, request.forbiddenObjects)) {
            continue;
        }
        const auto distance = util::distancePixels(projection, request.cursor, element.position);
        if (distance > kDefaultSnapTolerances.pointCapturePixels || (closest && distance >= closest->distancePixels)) {
            continue;
        }

        SnapCandidate candidate;
        candidate.result.empty = false;
        candidate.result.point = util::toPoint(element.position);
        util::setSnapObjects(candidate.result.pointSnap, kind, element.ref);
        candidate.distancePixels = distance;
        closest = candidate;
    }
    return closest;
}


std::optional<SnapCandidate> parseRequest(
    const SnapRequest& request,
    const core::sketch::Sketch& sketch,
    const app::SketchProjection& camera,
    const Picker& picker) {
    if (request.action == ActionType::Move) {
        return snapForMove(request, sketch, camera);
    }
    if (request.action != ActionType::Draw) {
        return std::nullopt;
    }
    return snapForDrawing(request,
                          sketch,
                          camera,
                          picker);
}
} // namespace

SnapSystem::SnapSystem(
    const core::sketch::Sketch& sketch,
    const app::SketchProjection& camera,
    const Picker& picker)
    : sketch_(sketch),
      camera_(camera),
      picker_(picker) {
}


std::optional<SnapResult> SnapSystem::getSnapCandidates(const SnapRequest& request) const {
    const auto candidate = parseRequest(request,
                                        sketch_,
                                        camera_,
                                        picker_);
    if (!candidate) {
        return std::nullopt;
    }
    return candidate->result;
}
} // namespace snap