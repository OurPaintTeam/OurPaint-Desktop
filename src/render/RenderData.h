#ifndef OURPAINT_RENDER_RENDER_DATA_H_
#define OURPAINT_RENDER_RENDER_DATA_H_

#include <cstddef>
#include <cstdint>
#include <vector>

namespace render {

enum class DepthMode {
    Tested,
    AlwaysOnTop  // Skip depth tests and writes. Later layers can still draw over this one.
};

enum class CoordinateSpace {
    World,
    Screen  // Logical pixels from the top left. Z is NDC depth in [-1, 1].
};

struct EdgeInstance {
    float a[3];
    float b[3];

    // Contiguous stroke attributes, in logical screen pixels.
    float phasePx;
    float widthPx;
    float periodPx;
    float featherPx;

    std::uint8_t rgba[4];

    std::uint32_t patternLayer;
};

struct PointInstance {
    float position[3];

    float sizePx;
    float featherPx;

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
};

struct RenderData {
    std::vector<EdgeInstance> edgeInstances;
    std::vector<PointInstance> pointInstances;
    std::vector<RenderLayer> layers;

    // Opaque buffer versions shared across scenes. Zero disables upload caching.
    std::uint64_t edgeRevision = 0;
    std::uint64_t pointRevision = 0;
};

}

#endif // ! OURPAINT_RENDER_RENDER_DATA_H_
