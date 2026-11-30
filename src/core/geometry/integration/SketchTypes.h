#ifndef OURPAINT_GEOMETRY_SKETCH_TYPES_H
#define OURPAINT_GEOMETRY_SKETCH_TYPES_H

#include "geometry/models/GeometryModels.h"

namespace geometry::integration
{
    // These types describe Sketch entities and references, not geometric primitives.
    using SketchEntity = core::sketch::SketchEntity;
    using GeometryRef = core::sketch::GeometryRef;
    using SubElement = core::sketch::SubElement;
}

#endif  // OURPAINT_GEOMETRY_SKETCH_TYPES_H
