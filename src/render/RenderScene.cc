#include "RenderScene.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace render {
namespace {

// A renderer can alternate between scenes, including copies of the same scene.
std::uint64_t nextRevision() {
    static std::atomic<std::uint64_t> next{1};
    return next.fetch_add(1, std::memory_order_relaxed);
}

std::uint8_t toByte(float channel) {
    return static_cast<std::uint8_t>(std::lround(std::clamp(channel, 0.0f, 1.0f) * 255.0f));
}

EdgeInstance makeInstance(const Edge& edge) {
    const StrokeStyle& style = edge.style;
    const Color& color = style.color;
    return {
        {edge.start.x, edge.start.y, edge.start.z},
        {edge.end.x, edge.end.y, edge.end.z},
        edge.phasePx,
        style.widthPx,
        style.periodPx,
        style.featherPx,
        {toByte(color.r), toByte(color.g), toByte(color.b), toByte(color.a)},
        static_cast<std::uint32_t>(style.pattern),
    };
}

PointInstance makeInstance(const Point& point) {
    const PointStyle& style = point.style;
    const Color& color = style.color;
    return {
        {point.position.x, point.position.y, point.position.z},
        style.sizePx,
        style.featherPx,
        {toByte(color.r), toByte(color.g), toByte(color.b), toByte(color.a)},
    };
}

}  // namespace

void RenderScene::invalidateContents(const LayerData& layer) {
    edgesDirty_ |= !layer.edges.empty();
    pointsDirty_ |= !layer.points.empty();
    textsDirty_ |= !layer.texts.empty();
}

LayerId RenderScene::createLayer(const LayerStyle& style) {
    const LayerId id{++layerIdGen_};
    layers_.emplace(id, LayerData{style, {}, {}});
    return id;
}

bool RenderScene::removeLayer(LayerId id) {
    if (!clearLayer(id)) {
        return false;
    }
    layers_.erase(id);
    return true;
}

bool RenderScene::clearLayer(LayerId id) {
    auto it = layers_.find(id);
    if (it == layers_.end()) {
        return false;
    }
    if (it->second.style.visible) {
        invalidateContents(it->second);
    }
    for (EdgeId edgeId : it->second.edges) {
        edges_.erase(edgeId);
    }
    for (PointId pointId : it->second.points) {
        points_.erase(pointId);
    }
    for (TextId textId : it->second.texts) {
        texts_.erase(textId);
    }
    it->second.edges.clear();
    it->second.points.clear();
    it->second.texts.clear();
    return true;
}

bool RenderScene::setLayerVisible(LayerId id, bool visible) {
    auto it = layers_.find(id);
    if (it == layers_.end()) {
        return false;
    }
    if (it->second.style.visible != visible) {
        it->second.style.visible = visible;
        invalidateContents(it->second);
    }
    return true;
}

bool RenderScene::setLayerStyle(LayerId id, const LayerStyle& style) {
    auto it = layers_.find(id);
    if (it == layers_.end()) {
        return false;
    }
    LayerStyle& previous = it->second.style;
    if (previous == style) {
        return true;
    }
    if (previous.visible != style.visible || (style.visible && previous.order != style.order)) {
        invalidateContents(it->second);
    }
    layersDirty_ = true;
    previous = style;
    return true;
}

EdgeId RenderScene::addEdge(LayerId layer, const Edge& edge) {
    auto layerIt = layers_.find(layer);
    if (layerIt == layers_.end()) {
        return EdgeId{0};
    }
    const EdgeId id{++edgeIdGen_};
    edges_.emplace(id, EdgeEntry{layer, edge});
    layerIt->second.edges.insert(id);
    edgesDirty_ |= layerIt->second.style.visible;
    return id;
}

bool RenderScene::updateEdge(EdgeId id, const Edge& edge) {
    auto it = edges_.find(id);
    if (it == edges_.end()) {
        return false;
    }
    it->second.edge = edge;
    edgesDirty_ |= layers_.at(it->second.layer).style.visible;
    return true;
}

bool RenderScene::removeEdge(EdgeId id) {
    auto it = edges_.find(id);
    if (it == edges_.end()) {
        return false;
    }
    auto& layer = layers_.at(it->second.layer);
    layer.edges.erase(id);
    edges_.erase(it);
    edgesDirty_ |= layer.style.visible;
    return true;
}

PointId RenderScene::addPoint(LayerId layer, const Point& point) {
    auto layerIt = layers_.find(layer);
    if (layerIt == layers_.end()) {
        return PointId{0};
    }
    const PointId id{++pointIdGen_};
    points_.emplace(id, PointEntry{layer, point});
    layerIt->second.points.insert(id);
    pointsDirty_ |= layerIt->second.style.visible;
    return id;
}

bool RenderScene::updatePoint(PointId id, const Point& point) {
    auto it = points_.find(id);
    if (it == points_.end()) {
        return false;
    }
    it->second.point = point;
    pointsDirty_ |= layers_.at(it->second.layer).style.visible;
    return true;
}

bool RenderScene::removePoint(PointId id) {
    auto it = points_.find(id);
    if (it == points_.end()) {
        return false;
    }
    auto& layer = layers_.at(it->second.layer);
    layer.points.erase(id);
    points_.erase(it);
    pointsDirty_ |= layer.style.visible;
    return true;
}

TextId RenderScene::addText(LayerId layer, const Text& text) {
    auto layerIt = layers_.find(layer);
    if (layerIt == layers_.end()) {
        return TextId{0};
    }
    const TextId id{++textIdGen_};
    texts_.emplace(id, TextEntry{layer, text});
    layerIt->second.texts.insert(id);
    textsDirty_ |= layerIt->second.style.visible;
    return id;
}

bool RenderScene::updateText(TextId id, const Text& text) {
    auto it = texts_.find(id);
    if (it == texts_.end()) {
        return false;
    }
    it->second.text = text;
    textsDirty_ |= layers_.at(it->second.layer).style.visible;
    return true;
}

bool RenderScene::removeText(TextId id) {
    auto it = texts_.find(id);
    if (it == texts_.end()) {
        return false;
    }
    auto& layer = layers_.at(it->second.layer);
    layer.texts.erase(id);
    texts_.erase(it);
    textsDirty_ |= layer.style.visible;
    return true;
}

void RenderScene::clear() {
    layers_.clear();
    edges_.clear();
    points_.clear();
    texts_.clear();
    edgesDirty_ = !data_.edgeInstances.empty();
    pointsDirty_ = !data_.pointInstances.empty();
    textsDirty_ = !data_.texts.empty();
}

const RenderData& RenderScene::renderData() {
    if (layersDirty_ || edgesDirty_ || pointsDirty_ || textsDirty_) {
        compileRenderData();
        layersDirty_ = false;
        edgesDirty_ = false;
        pointsDirty_ = false;
        textsDirty_ = false;
    }
    return data_;
}

void RenderScene::compileRenderData() {
    std::vector<LayerId> sortedLayers;
    sortedLayers.reserve(layers_.size());
    for (const auto& [id, layer] : layers_) {
        if (layer.style.visible && (!layer.edges.empty() || !layer.points.empty() || !layer.texts.empty())) {
            sortedLayers.push_back(id);
        }
    }
    std::sort(sortedLayers.begin(), sortedLayers.end(), [this](LayerId a, LayerId b) {
        const int orderA = layers_.at(a).style.order;
        const int orderB = layers_.at(b).style.order;
        return orderA == orderB ? a.value < b.value : orderA < orderB;
    });

    data_.layers.clear();
    data_.layers.reserve(sortedLayers.size());
    std::size_t edgeCount = 0;
    std::size_t pointCount = 0;
    std::size_t textCount = 0;
    for (LayerId id : sortedLayers) {
        const auto& layer = layers_.at(id);
        data_.layers.push_back({
            layer.style.depthMode,
            layer.style.space,
            {edgeCount, layer.edges.size()},
            {pointCount, layer.points.size()},
            {textCount, layer.texts.size()}
        });
        edgeCount += layer.edges.size();
        pointCount += layer.points.size();
        textCount += layer.texts.size();
    }

    if (edgesDirty_) {
        data_.edgeInstances.clear();
        data_.edgeInstances.reserve(edgeCount);
        for (LayerId id : sortedLayers) {
            for (EdgeId edgeId : layers_.at(id).edges) {
                data_.edgeInstances.push_back(makeInstance(edges_.at(edgeId).edge));
            }
        }
        data_.edgeRevision = nextRevision();
    }

    if (pointsDirty_) {
        data_.pointInstances.clear();
        data_.pointInstances.reserve(pointCount);
        for (LayerId id : sortedLayers) {
            for (PointId pointId : layers_.at(id).points) {
                data_.pointInstances.push_back(makeInstance(points_.at(pointId).point));
            }
        }
        data_.pointRevision = nextRevision();
    }

    if (textsDirty_) {
        data_.texts.clear();
        data_.texts.reserve(textCount);
        for (LayerId id : sortedLayers) {
            for (TextId textId : layers_.at(id).texts) {
                data_.texts.push_back(texts_.at(textId).text);
            }
        }
        data_.textRevision = nextRevision();
    }
}

}  // namespace render
