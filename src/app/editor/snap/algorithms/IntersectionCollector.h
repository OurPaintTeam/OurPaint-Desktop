#ifndef OURPAINT_INTERSECTIONCOLLECTOR_H
#define OURPAINT_INTERSECTIONCOLLECTOR_H

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

#include "geometry/GeometryMath.h"
#include "geometry/intersections/LineLineIntersection.h"
#include "Sketch.h"
#include "SnapSystem.h"
#include "SnapTypes.h"

namespace snap::intersection_collector {

namespace {

using core::sketch::GeometryRef;
using core::sketch::Line2;
using core::sketch::Point2;
using core::sketch::SubElement;
using core::sketch::Vec2;


struct Guide {
    Vec2 anchor;
    Vec2 direction;
    SnapKind kind = SnapKind::VirtualIntersection;
    GeometryRef source;
    SubElement sub = SubElement::Start;
};

inline bool isExtension(const Guide& g) noexcept {
    return g.kind == SnapKind::Collinear;
}

inline bool sameAnchor(const Guide& a, const Guide& b) noexcept {
    return geometry::detail::distanceSquared(a.anchor, b.anchor) <=
           geometry::EPSILON * geometry::EPSILON;
}

inline std::optional<Vec2> intersectGuides(const Guide& a, const Guide& b) {
    const double den = geometry::detail::cross(a.direction, b.direction);
    const double scale = std::hypot(a.direction.x, a.direction.y) *
                         std::hypot(b.direction.x, b.direction.y);
    if (std::abs(den) <= geometry::EPSILON * std::max(1.0, scale)) return std::nullopt;
    const Vec2 off = geometry::detail::subtract(b.anchor, a.anchor);
    const double t = geometry::detail::cross(off, b.direction) / den;
    return Vec2{a.anchor.x + t * a.direction.x, a.anchor.y + t * a.direction.y};
}


inline std::optional<Vec2> projectOntoGuide(const Guide& g, const Vec2& cursor) {
    const double len2 = geometry::detail::lengthSquared(g.direction);
    if (len2 <= geometry::EPSILON * geometry::EPSILON) return std::nullopt;
    const Vec2 off = geometry::detail::subtract(cursor, g.anchor);
    const double t = geometry::detail::dot(off, g.direction) / len2;
    return Vec2{g.anchor.x + t * g.direction.x, g.anchor.y + t * g.direction.y};
}

inline bool onSegmentOf(const Line2& line, const Vec2& p) {
    const Vec2 dir = geometry::detail::subtract(line.end, line.start);
    const double len2 = geometry::detail::lengthSquared(dir);
    if (len2 <= geometry::EPSILON * geometry::EPSILON) return false;
    const Vec2 off = geometry::detail::subtract(p, line.start);
    const double t = geometry::detail::dot(off, dir) / len2;
    return t >= -geometry::EPSILON && t <= 1.0 + geometry::EPSILON;
}


inline void generateGuides(const Line2& line, const GeometryRef& source,
                           std::vector<Guide>& out) {
    const Vec2 dir = geometry::detail::subtract(line.end, line.start);
    if (geometry::detail::lengthSquared(dir) <= geometry::EPSILON * geometry::EPSILON) return;
    const Vec2 perp{-dir.y, dir.x};
    const Vec2 mid = geometry::detail::midpoint(line);

    auto add = [&](Vec2 anchor, Vec2 direction, SnapKind kind, SubElement sub) {
        out.push_back({anchor, direction, kind, source, sub});
    };

    add(line.start, {1.0, 0.0}, SnapKind::Horizontal,    SubElement::Start);
    add(line.start, {0.0, 1.0}, SnapKind::Vertical,      SubElement::Start);
    add(line.start, perp,       SnapKind::Perpendicular, SubElement::Start);
    add(line.start, dir,        SnapKind::Collinear,     SubElement::Start);

    add(line.end,   {1.0, 0.0}, SnapKind::Horizontal,    SubElement::End);
    add(line.end,   {0.0, 1.0}, SnapKind::Vertical,      SubElement::End);
    add(line.end,   perp,       SnapKind::Perpendicular, SubElement::End);
    add(line.end,   dir,        SnapKind::Collinear,     SubElement::End);

    add(mid,        {1.0, 0.0}, SnapKind::Horizontal,    SubElement::Center);
    add(mid,        {0.0, 1.0}, SnapKind::Vertical,      SubElement::Center);
    add(mid,        perp,       SnapKind::Perpendicular, SubElement::Center);
}


inline SnapKind classify(const Guide& a, const Guide& b,
                         const Line2* lineA, const Line2* lineB,
                         const Vec2& p) {
    if (isExtension(a) && isExtension(b) && lineA && lineB) {
        const bool onA = onSegmentOf(*lineA, p);
        const bool onB = onSegmentOf(*lineB, p);
        if (onA && onB) return SnapKind::Intersection;
        if (onA || onB) return SnapKind::ExtendedIntersection;
    }
    return SnapKind::VirtualIntersection;
}


inline int kindRank(SnapKind k) noexcept {
    switch (k) {
        case SnapKind::Intersection:         return 2;
        case SnapKind::ExtendedIntersection: return 1;
        default:                             return 0;
    }
}

struct ActiveLine {
    GeometryRef ref;
    Line2 line;
    std::vector<Guide> guides;
};

inline void addUniqueObject(SnapResult::Snap& s, const GeometryRef& ref) {
    for (const auto& existing : s.objects) {
        if (existing.entity == ref.entity) return;
    }
    s.objects.push_back(ref);
}

inline void considerCandidate(std::optional<SnapCandidate>& best,
                              const Vec2& p, SnapKind kind,
                              const std::vector<const Guide*>& involved,
                              const SnapRequest& request, double tol2) {
    if (involved.empty()) return;
    const double d2 = geometry::detail::distanceSquared(p, request.cursor);
    if (d2 > tol2) return;

    const int prio = snapPriority(kind, request.primitive, request.drawState);

    if (best) {
        if (best->priority > prio) return;
        if (best->priority == prio) {
            const Vec2 bestP = best->result.point.position;
            const bool samePoint =
                geometry::detail::distanceSquared(bestP, p) <=
                geometry::EPSILON * geometry::EPSILON;
            if (samePoint) {
                const auto bestKind = best->result.snaps.empty()
                                    ? SnapKind::None
                                    : best->result.snaps[0].kind;
                if (kindRank(kind) <= kindRank(bestKind)) return;
            } else if (best->distanceSquared <= d2) {
                return;
            }
        }
    }

    SnapResult r;
    r.point = Point2{p};

    SnapResult::Snap s;
    s.kind = kind;
    for (const auto* g : involved) {
        s.guides.push_back({g->anchor, p});
        addUniqueObject(s, g->source);
    }
    r.snaps.push_back(std::move(s));

    best = SnapCandidate{std::move(r), d2, prio};
}

}  // namespace

inline std::optional<SnapCandidate> collect(
    const SnapRequest& request,
    const core::sketch::Sketch& sketch,
    const render::Camera2D& camera,
    double tolPixels)
{
    if (request.activeObjects.empty()) return std::nullopt;

    const double tolWorld = camera.screenLogicalToWorld(tolPixels);
    const double tol2 = tolWorld * tolWorld;

    std::vector<ActiveLine> active;
    active.reserve(request.activeObjects.size());
    for (const auto& ref : request.activeObjects) {
        if (active.size() >= 2) break;
        const auto ent = sketch.entity(ref.entity);
        if (!ent) continue;
        const auto* line = std::get_if<Line2>(&ent.value().geometry);
        if (!line) continue;
        ActiveLine al{ref, *line, {}};
        generateGuides(*line, ref, al.guides);
        if (!al.guides.empty()) active.push_back(std::move(al));
    }
    if (active.empty()) return std::nullopt;

    std::optional<SnapCandidate> best;


    for (const auto& al : active) {
        for (const auto& g : al.guides) {
            const auto p = projectOntoGuide(g, request.cursor);
            if (!p) continue;
            if (geometry::detail::distanceSquared(*p, g.anchor) <=
                geometry::EPSILON * geometry::EPSILON) continue;
            considerCandidate(best, *p, g.kind, {&g}, request, tol2);
        }
    }

    for (size_t li = 0; li < active.size(); ++li) {
        for (size_t lj = li; lj < active.size(); ++lj) {
            const auto& alA = active[li];
            const auto& alB = active[lj];

            for (const auto& ga : alA.guides) {
                for (const auto& gb : alB.guides) {
                    if (&ga == &gb) continue;

                    if (li == lj) {
                        if (sameAnchor(ga, gb)) continue;
                        if (isExtension(ga) && isExtension(gb)) continue;
                    }

                    const auto p = intersectGuides(ga, gb);
                    if (!p) continue;

                    if (geometry::detail::distanceSquared(*p, ga.anchor) <=
                        geometry::EPSILON * geometry::EPSILON) continue;
                    if (geometry::detail::distanceSquared(*p, gb.anchor) <=
                        geometry::EPSILON * geometry::EPSILON) continue;

                    const auto kind = classify(ga, gb, &alA.line, &alB.line, *p);
                    considerCandidate(best, *p, kind, {&ga, &gb}, request, tol2);
                }
            }
        }
    }

    return best;
}

}  // namespace snap::intersection_collector

#endif  // OURPAINT_INTERSECTIONCOLLECTOR_H