#ifndef OURPAINT_DIRECTION_COLLECT_H_
#define OURPAINT_DIRECTION_COLLECT_H_
#include <cmath>
#include <optional>
#include "Camera2D.h"
#include "Sketch.h"
#include "geometry/GeometryMath.h"
#include "SnapCollectorUtils.h"
namespace snap::direction_collector {
using namespace collector_detail;
using namespace core::sketch;
inline std::optional<SnapCandidate> collect(const SnapRequest& request,const Sketch& sketch,
                                            const render::Camera2D& camera,double tolerance) {
    if(request.primitive!=PrimitiveType::Line || request.drawState!=DrawState::End || request.anchors.empty()) return std::nullopt;
    const Vec2 anchor=request.anchors.front().position, cursor=request.cursor;
    const Vec2 delta=geometry::detail::subtract(cursor,anchor);
    if(geometry::detail::lengthSquared(delta)<=geometry::EPSILON*geometry::EPSILON) return std::nullopt;
    std::optional<SnapCandidate> best;
    auto onSegment=[&](const Line2& l,const Vec2& p) {
        const Vec2 d=geometry::detail::subtract(l.end,l.start);
        const double n=geometry::detail::lengthSquared(d);
        if(n<=geometry::EPSILON*geometry::EPSILON) return false;
        const double len=std::sqrt(n);
        const double tol=camera.screenLogicalToWorld(0.25);
        const double t=geometry::detail::dot(geometry::detail::subtract(p,l.start),d)/n;
        const double cross=std::abs(geometry::detail::cross(geometry::detail::subtract(p,l.start),d))/len;
        return t>=-tol/len && t<=1.0+tol/len && cross<=tol;
    };
    auto add=[&](Vec2 dir,SnapKind kind,const std::vector<GeometryRef>& dirObjects={}) {
        const double len2=geometry::detail::lengthSquared(dir);
        if(len2<=geometry::EPSILON*geometry::EPSILON) return;
        const double tDir=geometry::detail::dot(delta,dir)/len2;
        const Vec2 pDir=geometry::detail::add(anchor,geometry::detail::multiply(dir,tDir));
        const double dDir=pixels(pDir,cursor,camera);

        // A common point: direction from anchor intersects a line body or its
        // continuation. This keeps cursor on a stable point that satisfies both.
        std::optional<SnapCandidate> combined;
        double combinedDist=1e300;
        auto tryLine=[&](const GeometryRef& ref, const Line2& line) {
            // A parallel/collinear direction never crosses its own reference
            // line (the denominator below is zero), but a perpendicular does:
            // that foot is exactly the common point the new line should end on.
            const Vec2 ld=geometry::detail::subtract(line.end,line.start);
            const double den=geometry::detail::cross(dir,ld);
            if(std::abs(den)<=geometry::EPSILON) return;
            const Vec2 off=geometry::detail::subtract(line.start,anchor);
            const double t=geometry::detail::cross(off,ld)/den;
            const Vec2 p=geometry::detail::add(anchor,geometry::detail::multiply(dir,t));
            const double d=pixels(p,cursor,camera);
            if(d>tolerance || d>=combinedDist) return;
            const bool on=onSegment(line,p);
            const SnapKind pointKind=on?SnapKind::Coincident:SnapKind::AlignmentCoincident;
            const auto combinedKind=combineKinds(pointKind,kind);
            // Parallel/collinear with a body point has no combined kind yet;
            // fall through to the plain direction candidate.
            if(!combinedKind) return;
            SnapResult r;
            r.point=Point2{p};
            r.kind=pointKind;
            r.objects={ref};
            r.guides={{anchor,p}};
            if(!on) r.guides.push_back({line.start,line.end});
            SnapResult dirResult; dirResult.kind=kind; dirResult.objects=dirObjects;
            upgradeToCombined(r,dirResult,*combinedKind);
            SnapCandidate c;
            c.snaps.push_back(std::move(r));
            c.distancePixels=d;
            combined=std::move(c);
            combinedDist=d;
        };
        for(const auto& ref:request.activeObjects) {
            const auto e=sketch.entity(ref.entity); if(!e) continue;
            if(const auto* line=std::get_if<Line2>(&e.value().geometry)) tryLine(ref,*line);
        }
        // The first point may be off every active object; still let the
        // direction land on a line body elsewhere in the sketch.
        if(!combined && !dirObjects.empty()) {
            if(auto all=sketch.entities()) {
                for(const auto& entity:all.value()) {
                    if(forbidden(request,entity.id)) continue;
                    if(const auto* line=std::get_if<Line2>(&entity.geometry))
                        tryLine({entity.id,SubElement::Whole},*line);
                }
            }
        }
        if(combined) {
            consider(best,std::move(*combined),request,camera);
            return;
        }
        if(dDir>tolerance) return;
        auto candidate=makeCandidate(pDir,dDir,kind,dirObjects,{{anchor,pDir}});
        consider(best,std::move(candidate),request,camera);
    };
    add({1,0},SnapKind::Horizontal);
    add({0,1},SnapKind::Vertical);
    struct ActiveLine { GeometryRef ref; Vec2 start; Vec2 dir; };
    std::vector<ActiveLine> activeLines;
    for(const auto& ref:request.activeObjects) {
        const auto entity=sketch.entity(ref.entity); if(!entity) continue;
        const auto* line=std::get_if<Line2>(&entity.value().geometry); if(!line) continue;
        const Vec2 dir=geometry::detail::subtract(line->end,line->start);
        if(geometry::detail::lengthSquared(dir)<=geometry::EPSILON*geometry::EPSILON) continue;
        activeLines.push_back({ref,line->start,dir});
    }
    const bool hasActiveLine=!activeLines.empty();
    auto sameDir=[](const Vec2& a,const Vec2& b) {
        const double la=std::sqrt(geometry::detail::lengthSquared(a));
        const double lb=std::sqrt(geometry::detail::lengthSquared(b));
        if(la<=geometry::EPSILON||lb<=geometry::EPSILON) return false;
        return std::abs(geometry::detail::cross(a,b))/(la*lb)<=1e-8;
    };
    for(size_t i=0;i<activeLines.size();++i) {
        const auto& al=activeLines[i];
        const double distance=std::abs(geometry::detail::cross(
            geometry::detail::subtract(anchor,al.start),al.dir))/std::sqrt(geometry::detail::lengthSquared(al.dir));
        // A line perpendicular/parallel to one active line is also so to any
        // active line with the same direction.
        std::vector<GeometryRef> group;
        for(const auto& other:activeLines)
            if(sameDir(al.dir,other.dir)) group.push_back(other.ref);
        const SnapKind kind=distance<=camera.screenLogicalToWorld(0.25)?SnapKind::Collinear:SnapKind::Parallel;
        add(al.dir,kind,group);
        add({-al.dir.y,al.dir.x},SnapKind::Perpendicular,group);
    }
    // No active line: the anchor may still share a point with a sketch line
    // (its endpoint or an interior point), or the perpendicular foot from a
    // free anchor may land on a line near the cursor. Both give a common point
    // that satisfies both the body and the perpendicular constraint.
    if(!hasActiveLine) {
        auto all=sketch.entities();
        if(all) {
            for(const auto& entity:all.value()) {
                if(forbidden(request,entity.id)) continue;
                const auto* line=std::get_if<Line2>(&entity.geometry); if(!line) continue;
                const Vec2 dir=geometry::detail::subtract(line->end,line->start);
                const double len2=geometry::detail::lengthSquared(dir);
                if(len2<=geometry::EPSILON*geometry::EPSILON) continue;
                const double len=std::sqrt(len2);
                const Vec2 fromStart=geometry::detail::subtract(anchor,line->start);
                const double t=geometry::detail::dot(fromStart,dir)/len2;
                const double distance=std::abs(geometry::detail::cross(fromStart,dir))/len;
                const Vec2 foot=geometry::detail::add(line->start,geometry::detail::multiply(dir,t));
                const double tol=camera.screenLogicalToWorld(0.25);
                // Anchor on the line, or the perpendicular foot near the
                // cursor. The foot may sit on the continuation, not only the
                // segment, so no t-range check here.
                if(distance>tol && pixels(foot,cursor,camera)>tolerance) continue;
                const GeometryRef ref{entity.id,SubElement::Whole};
                add({-dir.y,dir.x},SnapKind::Perpendicular,{ref});
            }
        }
    }
    return best;
}
} // namespace snap::direction_collector

namespace snap {
struct DirectionCollector {
    static std::optional<SnapCandidate> collect(const SnapRequest& r, const core::sketch::Sketch& s,
                                                const render::Camera2D& c, double t) {
        return direction_collector::collect(r,s,c,t);
    }
};
}

#endif
