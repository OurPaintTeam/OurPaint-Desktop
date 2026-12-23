#ifndef OURPAINT_APP_CPU_3D_PICKER_H_
#define OURPAINT_APP_CPU_3D_PICKER_H_

#include <optional>
#include <vector>

#include "Picker.h"
#include "RectSelectionMode.h"

namespace app {
class SketchPrimitives;
}

// Converts clicks and selection rectangles to sketch references. The picker
// borrows the same SketchPrimitives as the scene builder and projects them
// through the current camera. A linear scan in logical pixels keeps the hit
// radius independent of zoom, view angle and framebuffer scale. A point takes
// precedence over the curve that owns it so its handle can be dragged.
class Cpu3dPicker : public Picker {
public:
    explicit Cpu3dPicker(app::SketchPrimitives& primitives) : primitives_(primitives) {}

    std::optional<GeometryPickResult> pickGeometryAtScreenLogical(double x, double y) const override;
    std::optional<GeometryPickResult> pickPointAtScreenLogical(double x, double y) const override;
    std::optional<GeometryPickResult> pickCurveAtScreenLogical(double x, double y, std::optional<core::sketch::EntityKind> kind = std::nullopt) const;
    std::optional<GeometryPickResult> pickLineAtScreenLogical(double x, double y) const override;
    std::optional<GeometryPickResult> pickCircleAtScreenLogical(double x, double y) const override;
    std::optional<GeometryPickResult> pickArcAtScreenLogical(double x, double y) const override;
    std::vector<core::sketch::GeometryRef> pickInRectAtScreenLogical(double x1, double y1, double x2, double y2,
                                                                     app::RectSelectionMode mode = app::RectSelectionMode::Crossing) const override;

private:
    app::SketchPrimitives& primitives_;
};

#endif  // OURPAINT_APP_CPU_3D_PICKER_H_
