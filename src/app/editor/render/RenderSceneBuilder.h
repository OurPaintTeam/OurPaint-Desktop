#ifndef OURPAINT_APPLICATION_RENDER_SCENE_BUILDER_H_
#define OURPAINT_APPLICATION_RENDER_SCENE_BUILDER_H_

#include "RenderScene.h"

class OverlayModel;
namespace app {
class ConstraintLayout;
class SketchPrimitives;
struct ViewportStyle;
}  // namespace app

// Turns the view's pickable geometry and transient tool state into render
// layers. The scene keeps its static grid and base geometry between frames,
// while previews, highlights and screen annotations may change on every move.
// The controller owns the scene. Its layer IDs must outlive the builder.
class RenderSceneBuilder {
public:
    RenderSceneBuilder(app::SketchPrimitives& primitives,
                       const OverlayModel& overlay,
                       const app::ViewportStyle& style,
                       render::RenderScene& scene,
                       const app::ConstraintLayout& constraints);

    void rebuild();
    void setGridVisible(bool visible) { scene_.setLayerVisible(grid_, visible); }

private:
    void buildGrid();
    void buildAxes();
    void buildSketch();
    void buildPreview();
    void buildConstraints();
    void buildSelectionRectangle();

    app::SketchPrimitives& primitives_;
    const OverlayModel& overlay_;
    const app::ViewportStyle& style_;
    render::RenderScene& scene_;
    const app::ConstraintLayout& constraints_;

    render::LayerId grid_;
    render::LayerId geometry_;
    render::LayerId highlights_;
    render::LayerId points_;
    render::LayerId preview_;
    render::LayerId markers_;
    render::LayerId screen_;

    std::size_t revision_ = 0;
    render::StrokeStyle lineStyle_;
    render::StrokeStyle circleStyle_;
    render::PointStyle pointStyle_;
    render::Color constructionColor_;
};

#endif  // OURPAINT_APPLICATION_RENDER_SCENE_BUILDER_H_
