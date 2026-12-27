#ifndef OURPAINT_RENDER_RENDER_DATA_H_
#define OURPAINT_RENDER_RENDER_DATA_H_

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "Base.h"

namespace render {

struct EdgeInstance {
    float a[3];
    float b[3];

    // Contiguous stroke attributes, in logical screen pixels.
    float phasePx;
    float halfWidthPx;
    float periodPx;
    float featherPx;

    std::uint8_t rgba[4];

    std::uint32_t patternLayer;
};

struct PointInstance {
    float position[3];

    float radiusPx;
    float featherPx;

    std::uint8_t rgba[4];
};

struct GlyphInstance {
    float anchor[3];

    float rectMinPx[2];
    float rectSizePx[2];

    float offsetPx[2];
    float rotation[2];  // cos, sin

    float uvMin[2];
    float uvMax[2];

    std::uint32_t page;
    std::uint8_t rgba[4];
};

struct InstanceRange {
    std::size_t first = 0;
    std::size_t count = 0;
};

// Each visible layer draws its edges, then its points, before the next layer starts.
struct RenderLayer {
    DepthMode depthMode = DepthMode::Tested;
    CoordinateSpace space = CoordinateSpace::World;

    InstanceRange edges;
    InstanceRange points;
    InstanceRange texts;
};

struct RenderData {
    std::vector<EdgeInstance> edgeInstances;
    std::vector<PointInstance> pointInstances;
    std::vector<Text> texts;
    std::vector<RenderLayer> layers;

    // Opaque buffer versions shared across scenes. Zero disables upload caching.
    std::uint64_t edgeRevision = 0;
    std::uint64_t pointRevision = 0;
    std::uint64_t textRevision = 0;

    // Both RenderScene and directly populated batches can feed the same renderer.
    static std::uint64_t nextRevision() {
        static std::atomic<std::uint64_t> next{1};
        return next.fetch_add(1, std::memory_order_relaxed);
    }
};

}

#endif // ! OURPAINT_RENDER_RENDER_DATA_H_
