#ifndef OURPAINT_EXAMPLES_RENDER_IRENDERER_H_
#define OURPAINT_EXAMPLES_RENDER_IRENDERER_H_

#include <functional>
#include <memory>
#include <span>

#include <glm/glm.hpp>

namespace render {

// Positions use model units in the geometry resource's local 3D coordinates.
struct Segment3 {
    glm::dvec3 start;
    glm::dvec3 end;
};

struct Circle3 {
    glm::dvec3 center;
    glm::dvec3 unitNormal;
    double radius;
};

struct Polyline3 {
    std::span<const glm::dvec3> vertices;
    bool closed = false;
};

// All input spans, including polyline vertices, are borrowed for the call only.
struct GeometryData {
    std::span<const glm::dvec3> pointMarkers{};
    std::span<const Segment3> segments{};
    std::span<const Circle3> circles{};
    std::span<const Polyline3> polylines{};
};

class GeometryResource {
public:
    virtual ~GeometryResource() = default;
    GeometryResource(const GeometryResource&) = delete;
    GeometryResource& operator=(const GeometryResource&) = delete;

protected:
    GeometryResource() = default;
};

struct DrawStyle {
    glm::vec4 color{1.0f};
    float strokeWidthUiPx = 1.5f;
    float markerRadiusUiPx = 4.0f;
};

struct DrawItem {
    std::reference_wrapper<const GeometryResource> geometry;
    glm::dmat4 localToWorld{1.0};
    DrawStyle style{};
};

struct FrameView {
    // Homogeneous clip coordinates use a depth range of [-w, w].
    glm::dmat4 worldToClip{1.0};
    glm::ivec2 framebufferSizePx{1, 1};
    double devicePixelRatio = 1.0;
};

// Resources belong to one renderer. For OpenGL the host keeps its context current
// during these calls and when destroying resources and the renderer.
class IRenderer {
public:
    virtual ~IRenderer() = default;

    // Keep the result within the lifetime of its creating renderer. Null indicates failure.
    [[nodiscard]] virtual std::unique_ptr<GeometryResource> createGeometry(const GeometryData& data) = 0;

    // Replace the contents while preserving the resource identity. On failure keep the previous contents.
    [[nodiscard]] virtual bool updateGeometry(GeometryResource& resource, const GeometryData& data) = 0;

    // Draw into the host-selected target. Items and their resources are borrowed for this call.
    // Markers face the camera. Stroke width and marker radius are measured in logical pixels.
    virtual void render(const FrameView& view, std::span<const DrawItem> items) = 0;
};

}  // namespace render

#endif  // OURPAINT_EXAMPLES_RENDER_IRENDERER_H_
