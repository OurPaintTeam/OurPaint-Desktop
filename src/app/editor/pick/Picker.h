#ifndef OURPAINT_APP_PICKER_H_
#define OURPAINT_APP_PICKER_H_

#include <glm/vec2.hpp>
#include <optional>
#include <variant>
#include <vector>

#include "RectSelectionMode.h"
#include "SketchTypes.h"

namespace app {
class ConstraintLayout;
}

struct GeometryPickResult {
    core::sketch::GeometryRef ref;
};

struct DimensionPickResult {
    enum class Part {
        Label,
        Body
    };
    core::sketch::ConstraintId constraint;
    Part part;
    glm::dvec2 labelCenter;
    double distancePx;
};

using PickResult = std::variant<GeometryPickResult, DimensionPickResult>;

// Shared hit-testing contract for editor tools. Dimension labels and strokes
// already live in logical screen pixels, so their tests and priority relative
// to sketch points are handled here. The concrete picker projects the geometry.
class Picker {
public:
    virtual ~Picker() = default;
    // Priority is dimension label, sketch point, dimension body, then curve.
    std::optional<PickResult> pickAtScreenLogical(double x, double y, const app::ConstraintLayout& layout) const;
    std::optional<DimensionPickResult> pickSelectableDimensionAtScreenLogical(double x, double y, const app::ConstraintLayout& layout) const;
    std::optional<DimensionPickResult> pickDimensionAtScreenLogical(double x, double y, const app::ConstraintLayout& layout) const;

    virtual std::optional<GeometryPickResult> pickGeometryAtScreenLogical(double x, double y) const = 0;
    virtual std::optional<GeometryPickResult> pickPointAtScreenLogical(double x, double y) const = 0;
    virtual std::optional<GeometryPickResult> pickLineAtScreenLogical(double x, double y) const = 0;
    virtual std::optional<GeometryPickResult> pickCircleAtScreenLogical(double x, double y) const = 0;
    virtual std::optional<GeometryPickResult> pickArcAtScreenLogical(double x, double y) const = 0;
    virtual std::vector<core::sketch::GeometryRef> pickInRectAtScreenLogical(double x1, double y1, double x2, double y2,
                                                                             app::RectSelectionMode mode = app::RectSelectionMode::Crossing) const = 0;
};

#endif  // OURPAINT_APP_PICKER_H_
