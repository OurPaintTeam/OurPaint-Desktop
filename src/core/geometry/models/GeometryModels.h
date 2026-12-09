#ifndef OURPAINT_GEOMETRY_MODELS_H
#define OURPAINT_GEOMETRY_MODELS_H

#include "sketch/SketchTypes.h"

namespace geometry::models
{
    // Geometry uses the existing Sketch-owned value types as its canonical models.
    using Vec2 = core::sketch::Vec2;
    using Point2 = core::sketch::Point2;
    using Line2 = core::sketch::Line2;
    using Circle2 = core::sketch::Circle2;
    using Arc2 = core::sketch::Arc2;
}

namespace geometry
{
    using models::Vec2;
    using models::Point2;
    using models::Line2;
    using models::Circle2;
    using models::Arc2;
}

#endif  // OURPAINT_GEOMETRY_MODELS_H
