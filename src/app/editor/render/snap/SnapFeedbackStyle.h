#ifndef OURPAINT_APPLICATION_SNAP_FEEDBACK_STYLE_H_
#define OURPAINT_APPLICATION_SNAP_FEEDBACK_STYLE_H_

#include "../../../../render/RenderScene.h"

namespace app {

// The screen-space glyph and stroke sizes use logical pixels.
struct SnapFeedbackStyle {
    render::StrokeStyle marker;
    render::PointStyle referencePoint;
    render::StrokeStyle referenceCurve;
    render::StrokeStyle guide;
    double glyphSizePx = 10.0;
};

}  // namespace app

#endif  // OURPAINT_APPLICATION_SNAP_FEEDBACK_STYLE_H_
