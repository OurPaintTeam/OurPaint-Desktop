#include "BasicExample.h"

#include "imgui.h"

namespace render {

void BasicExample::init(text::TextSystem& textSystem) {
    if (auto run = textSystem.layout("To", 16.5); run && !run->glyphs.empty()) {
        textSystem.rasterizeGlyph(run->glyphs.front().glyphId, 36);
    }
    const LayerId geometry = scene_.createLayer({.order = 10});
    const LayerId markers = scene_.createLayer({.order = 20, .depthMode = DepthMode::AlwaysOnTop});

    const LayerId textLayerId = scene_.createLayer({.order = 30, .depthMode = DepthMode::AlwaysOnTop});
    Text text;
    text.utf8Text = "Hello!";
    scene_.addText(textLayerId, text);

    Edge edge;
    edge.start = {0, 0, 0};
    edge.end = {1, 0, 0};

    edge.style.color = {1, 0, 0, 1};
    edge.style.halfWidth = 50.0f;
    edge.style.featherPx = 0.5f;
    edge.style.periodPx = 40.0f;
    edge.style.pattern = StipplePattern::CONTINUOUS;

    scene_.addEdge(geometry, edge);

    edge.end = {0, 1, 0};
    edge.style.color = {0, 1, 0, 1};
    scene_.addEdge(geometry, edge);

    edge.end = {0, 0, 1};
    edge.style.color = {0, 0, 1, 1};
    scene_.addEdge(geometry, edge);

    Point point;
    point.position = {1, 0, 0};
    point.style.color = {1, 1, 1, 1};
    point.style.sizePx = 10.f;
    point.style.featherPx = 0.5f;

    scene_.addPoint(markers, point);

    // Hold Space to show a 100-pixel ruler anchored to the top left of the viewport.
    ruler_ = scene_.createLayer({
        .order = 30,
        .visible = false,
        .depthMode = DepthMode::AlwaysOnTop,
        .space = CoordinateSpace::Screen,
    });
    Edge scale;
    scale.start = {24, 24, 0};
    scale.end = {124, 24, 0};
    scale.style.color = {0.04f, 0.28f, 0.52f, 1};
    scale.style.halfWidth = 2.0f;
    scale.style.featherPx = 0.5f;
    scene_.addEdge(ruler_, scale);
    scene_.addPoint(ruler_, {.position = scale.start, .style = {.color = scale.style.color}});
    scene_.addPoint(ruler_, {.position = scale.end, .style = {.color = scale.style.color}});
}

void BasicExample::resetCamera(Camera& camera) {
    camera.setTarget({0, 0, 0});
    camera.setStandardView(StandardView::FrontTopRight);
    camera.zoom(3.0f / camera.distance());
}

void BasicExample::processInput() {
    scene_.setLayerVisible(ruler_, !ImGui::GetIO().WantCaptureKeyboard && ImGui::IsKeyDown(ImGuiKey_Space));
}

void BasicExample::drawControls() {
    ImGui::TextDisabled("Hold Space to show the 100 px ruler");
}

const RenderData& BasicExample::renderData() {
    return scene_.renderData();
}

}  // namespace render
