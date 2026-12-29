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

    GLuint textVAO_{0};
    GLuint textVBO_{0};
    Shader textShader_;

    GLint textMatrixLoc_{-1};
    GLint textViewportLoc_{-1};
    GLint textAtlasLoc_{-1};

    std::uint64_t uploadedTextRevision_{0};
    std::uint64_t atlasFontRevision_{0};

    std::vector<GlyphInstance> glyphInstances_;
    std::vector<std::size_t> firstGlyph_;

    struct TextCacheKey {
        std::uint64_t textRevision;
        std::uint64_t fontRevision;
        std::uint64_t atlasGeneration;
        double devicePixelRatio;

        bool operator==(const TextCacheKey&) const = default;
    };
    std::optional<TextCacheKey> preparedTextKey_;

    bool initTextPipeline();
    bool prepareTexts(const RenderData& data, double devicePixelRatio);
    bool rebuildTexts(const RenderData& data, double devicePixelRatio);
    void renderTexts(InstanceRange range, const glm::mat4& mvp, glm::vec2 viewportPx);
};

}

#endif // ! OURPAINT_RENDER_OPENGL_3D_RENDERER_H_
