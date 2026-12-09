#ifndef OURPAINT_RENDER_OPENGL_3D_RENDERER_H_
#define OURPAINT_RENDER_OPENGL_3D_RENDERER_H_

#include <vector>
#include <glad/gl.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "Camera3D.h"
#include "Types.h"
#include "Wrappers.h"

#include "Shaders.h"

namespace render {

struct RenderData {
    std::vector<Edge> edges;
};

class OpenGL3dRenderer {
public:
    bool init();
    void shutdown();
    void resize(int width, int height);
    void render(const RenderData& data, const Camera3D& camera);

private:
    int width_{1};
    int height_{1};

    const char* vertSrc = shaders::line_vert;
    const char* fragSrc = shaders::line_frag;

    GLuint edgeVAO_{0};
    GLuint edgeVBO_{0};
    Shader edgeShader;

private:
    bool initEdgePipeline();
};

}

#endif // ! OURPAINT_RENDER_OPENGL_3D_RENDERER_H_