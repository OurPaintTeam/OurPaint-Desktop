#include "OpenGL3dRenderer.h"

#include <string>

using namespace render;

bool OpenGL3dRenderer::init() {
    glEnable(GL_DEPTH_TEST);

    if (!initEdgePipeline()) {
        return false;
    }

    return true;
}

void OpenGL3dRenderer::shutdown() {
    edgeShader.clear();
    if (edgeVAO_) {
        glDeleteVertexArrays(1, &edgeVAO_);
    }
    if (edgeVBO_) {
        glDeleteBuffers(1, &edgeVBO_);
    }
    edgeVAO_ = 0;
    edgeVBO_ = 0;
}

void OpenGL3dRenderer::resize(int width, int height) {
    width_ = std::max(width, 1);
    height_ = std::max(height, 1);

    glViewport(0, 0, width_, height_);
}

void OpenGL3dRenderer::render(const RenderData& data, const Camera3D& camera) {
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    if (data.edges.empty() || !edgeVBO_) {
        return;
    }

    edgeShader.enable();

    edgeShader.setUniformMatrix("uViewProj", camera.viewProjectionMatrix());

    glBindVertexArray(edgeVAO_);
    glBindBuffer(GL_ARRAY_BUFFER, edgeVBO_);

    const float halfWidth = 0.01f;
    const glm::vec3 forward = camera.forward();
    const glm::vec3 eye = camera.position();

    for (const Edge& edge : data.edges) {
        const glm::vec3 d = edge.end - edge.start;
        const float len = glm::length(d);
        if (len < 1e-6f) {
            continue;
        }

        // Face the strip toward the camera. An end-on edge projects to a point.
        const glm::vec3 viewDirection = camera.isOrthographic() ? forward : edge.start - eye;
        const glm::vec3 across = glm::cross(d / len, viewDirection);
        const float acrossLength = glm::length(across);
        if (acrossLength <= 1e-6f * glm::length(viewDirection)) {
            continue;
        }
        const glm::vec3 n = across * (halfWidth / acrossLength);

        glm::vec3 p0 = edge.start - n;
        glm::vec3 p1 = edge.start + n;
        glm::vec3 p2 = edge.end   - n;
        glm::vec3 p3 = edge.end   + n;

        const float verts[18] = {
            p0.x, p0.y, p0.z,
            p1.x, p1.y, p1.z,
            p2.x, p2.y, p2.z,

            p1.x, p1.y, p1.z,
            p2.x, p2.y, p2.z,
            p3.x, p3.y, p3.z
        };

        edgeShader.setUniformColor("uColor", edge.style.color);
        glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_DYNAMIC_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }
}

bool OpenGL3dRenderer::initEdgePipeline() {
    edgeShader.setVertexShaderSource(vertSrc);
    edgeShader.setFragmentShaderSource(fragSrc);
    edgeShader.compile();

    glGenVertexArrays(1, &edgeVAO_);
    glBindVertexArray(edgeVAO_);

    glGenBuffers(1, &edgeVBO_);
    glBindBuffer(GL_ARRAY_BUFFER, edgeVBO_);

    // location = 0
    glVertexAttribPointer(
        0,
        3,
        GL_FLOAT,
        GL_FALSE,
        3 * sizeof(float),
        static_cast<void*>(0));
    glEnableVertexAttribArray(0);

    return true;
}


