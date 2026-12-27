#ifndef OURPAINT_RENDER_OPENGL_3D_RENDERER_H_
#define OURPAINT_RENDER_OPENGL_3D_RENDERER_H_

#include <glad/gl.h>

#include "../Camera.h"
#include "../RenderData.h"
#include "../TextSystem.h"
#include "../Wrappers.h"
#include "GlyphAtlas.h"

namespace render {

class OpenGLRenderer {
public:
    explicit OpenGLRenderer(text::TextSystem& textSystem);
    ~OpenGLRenderer();
    OpenGLRenderer(const OpenGLRenderer&) = delete;
    OpenGLRenderer& operator=(const OpenGLRenderer&) = delete;

    bool init();
    void shutdown();
    // Use framebuffer dimensions here and logical dimensions in Camera3D::setViewport.
    void resize(int width, int height);
    void render(const RenderData& data, const Camera& camera);

private:
    // Edges
    GLuint edgeVAO_{0};
    GLuint edgeVBO_{0};
    GLuint edgeTexture_{0};
    std::uint64_t uploadedEdgeRevision_{0};
    Shader edgeShader_;

    GLint edgeMatrixLoc_{-1};
    GLint edgeViewportLoc_{-1};
    GLint patternLoc_{-1};
    GLint renderPassLoc_{-1};

    bool initEdgePipeline();
    void renderEdges(InstanceRange range, const glm::mat4& mvp, glm::vec2 viewportPx);

    // Points
    GLuint pointVAO_{0};
    GLuint pointVBO_{0};
    std::uint64_t uploadedPointRevision_{0};

    Shader pointShader_;

    GLint pointMatrixLoc_{-1};
    GLint pointViewportLoc_{-1};

    bool initPointPipeline();
    void renderPoints(InstanceRange range, const glm::mat4& mvp, glm::vec2 viewportPx);

    // Texts
    text::TextSystem& textSystem_;
    GlyphAtlas atlas_;

    bool initTextPipeline();
    void renderTexts(const RenderData& data, const Camera& camera);
};

}

#endif // ! OURPAINT_RENDER_OPENGL_3D_RENDERER_H_
