#ifndef OURPAINT_APP_SKETCH_PRIMITIVES_H_
#define OURPAINT_APP_SKETCH_PRIMITIVES_H_

#include <span>
#include <vector>

#include "Camera3D.h"
#include "Sketch.h"

namespace app {

// The sketch owns exact curves and named points. The renderer draws straight
// edges, and the picker needs to recover the original GeometryRef from a hit.
// SketchPrimitives bridges the two: each curve owns a range of chords in a flat
// array, and each point keeps its sub-element reference (including NURBS indices).
// Drawing and picking read the same approximation, even between an edit and the
// next paint event. Grid lines, previews and decorations never become pickable.
//
// SketchEditor owns one instance per view because the chord tolerance depends
// on zoom. The sketch and camera are borrowed. update() compares the latest
// sketch snapshot and tolerance, then rebuilds the arrays only when needed.
// The revision lets RenderSceneBuilder detect updates made by the picker.
class SketchPrimitives {
public:
    struct Point {
        core::sketch::GeometryRef ref;
        glm::vec3 position;
    };
    struct Segment {
        glm::vec3 start;
        glm::vec3 end;
    };
    struct Curve {
        core::sketch::GeometryRef ref;
        core::sketch::EntityKind kind;
        bool construction;
        std::size_t first;
        std::size_t count;
    };

    SketchPrimitives(const core::sketch::Sketch& sketch, const render::Camera3D& camera) : sketch_(sketch), camera_(camera) {}

    // Refresh before a pick or a frame. Spans are valid until the revision changes.
    void update();
    std::size_t revision() const { return revision_; }
    const render::Camera3D& camera() const { return camera_; }
    double tolerance() const { return 0.25 * camera_.worldUnitsPerPixel(); }
    std::span<const Point> points() const { return points_; }
    std::span<const Curve> curves() const { return curves_; }
    std::span<const Segment> segments(const Curve& curve) const { return std::span(segments_).subspan(curve.first, curve.count); }

private:
    const core::sketch::Sketch& sketch_;
    const render::Camera3D& camera_;
    std::size_t revision_ = 0;
    double tolerance_ = 0;
    std::vector<core::sketch::SketchEntity> entities_;
    std::vector<Point> points_;
    std::vector<Curve> curves_;
    std::vector<Segment> segments_;
};

}  // namespace app

#endif  // OURPAINT_APP_SKETCH_PRIMITIVES_H_
