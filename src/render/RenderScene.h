#ifndef OURPAINT_RENDER_RENDERSCENE_H_
#define OURPAINT_RENDER_RENDERSCENE_H_

#include <compare>
#include <cstdint>
#include <set>
#include <unordered_map>

#include "RenderData.h"

namespace render {

class RenderScene {
public:
    // Layers
    LayerId createLayer(const LayerStyle& style = {});
    bool removeLayer(LayerId id);
    // Keep the layer and its style, invalidating all its primitive IDs.
    bool clearLayer(LayerId id);

    bool setLayerVisible(LayerId id, bool visible);
    bool setLayerStyle(LayerId id, const LayerStyle& style);

    // Adding to a missing layer returns an invalid ID. Stale IDs never insert objects.
    EdgeId addEdge(LayerId layer, const Edge& edge);
    bool updateEdge(EdgeId id, const Edge& edge);
    bool removeEdge(EdgeId id);

    PointId addPoint(LayerId layer, const Point& point);
    bool updatePoint(PointId id, const Point& point);
    bool removePoint(PointId id);

    // RenderScene
    TextId addText(LayerId layer, const Text& text);
    bool updateText(TextId id, const Text& text);
    bool removeText(TextId id);

    // Remove all layers and their contents. Issued IDs are not reset.
    void clear();
    // The scene owns this data. Request it again after editing the scene.
    const RenderData& renderData();

private:
    struct LayerData {
        LayerStyle style;
        // Keep overlapping translucent primitives in creation order.
        std::set<EdgeId> edges;
        std::set<PointId> points;
        std::set<TextId> texts;
    };

    struct EdgeEntry {
        LayerId layer;
        Edge edge;
    };

    struct PointEntry {
        LayerId layer;
        Point point;
    };

    struct TextEntry {
        LayerId layer;
        Text text;
    };

    void invalidateContents(const LayerData& layer);
    void compileRenderData();

    RenderData data_;
    std::unordered_map<LayerId, LayerData,  IdHash> layers_;
    std::unordered_map<EdgeId,  EdgeEntry,  IdHash> edges_;
    std::unordered_map<PointId, PointEntry, IdHash> points_;
    std::unordered_map<TextId,  TextEntry,  IdHash> texts_;

    uint32_t layerIdGen_ = 0;
    uint32_t edgeIdGen_  = 0;
    uint32_t pointIdGen_ = 0;
    uint32_t textIdGen_  = 0;

    bool layersDirty_ = false;
    bool edgesDirty_  = false;
    bool pointsDirty_ = false;
    bool textsDirty_  = false;
};

}

#endif // ! OURPAINT_RENDER_RENDERSCENE_H_
