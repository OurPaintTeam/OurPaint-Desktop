#ifndef OURPAINT_APP_SKETCH_PROJECTION_H_
#define OURPAINT_APP_SKETCH_PROJECTION_H_

#include <optional>

#include "Camera3D.h"

namespace app {

// Maps the editor's 2D sketch plane to the 3D view and back. The sketch stores
// XY coordinates, while input and annotations use logical pixels from the top left.
// After an orbit, a center and a zoom factor no longer describe that mapping.
// Tools therefore intersect the cursor ray with the same plane used for drawing.
//
// Each editor owns one projection. It borrows the view's live camera so changes
// to the viewport, orientation or projection take effect without synchronizing
// a second camera. Missing intersections are explicit: tools can skip an edit
// without losing the selection or the last valid step of a construction.
class SketchProjection {
public:
    explicit SketchProjection(const render::Camera3D& camera) : camera_(camera) {}

    static glm::vec3 sketchToWorld(glm::dvec2 point);
    [[nodiscard]] std::optional<glm::dvec2> sketchToScreen(glm::dvec2 point) const;
    [[nodiscard]] std::optional<glm::dvec2> screenToSketch(glm::dvec2 screen) const;
    bool isPlanView() const;

    // Nominal scale at the camera target. Project endpoints to measure a tilted segment.
    double pixelsPerUnit() const { return 1.0 / camera_.worldUnitsPerPixel(); }

private:
    const render::Camera3D& camera_;
};

}  // namespace app

#endif  // OURPAINT_APP_SKETCH_PROJECTION_H_
