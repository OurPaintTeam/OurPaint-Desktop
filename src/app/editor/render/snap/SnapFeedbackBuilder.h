#ifndef OURPAINT_APP_SNAP_FEEDBACK_BUILDER_H_
#define OURPAINT_APP_SNAP_FEEDBACK_BUILDER_H_

namespace render {
class RenderScene;
class Camera3D;
struct LayerId;
}  // namespace render

namespace app {

struct SnapFeedback;
struct SnapFeedbackStyle;

void appendSnapFeedback(const SnapFeedback& feedback, const render::Camera3D& camera, const SnapFeedbackStyle& style, render::RenderScene& scene,
                        render::LayerId screen);

}  // namespace app

#endif  // OURPAINT_APP_SNAP_FEEDBACK_BUILDER_H_
