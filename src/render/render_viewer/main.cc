#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <glad/gl.h>

#include <cmath>
#include <cstdio>
#include <iostream>
#include <optional>

#include "OpenGLRenderer.h"
#include "RenderScene.h"

using namespace render;

void error_callback(int, const char* description) {
    fprintf(stderr, "Error: %s\n", description);
}

static void key_callback(GLFWwindow* window, int key, int, int action, int) {
    if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS) {
        glfwSetWindowShouldClose(window, GLFW_TRUE);
    }
}

void processCameraInput(GLFWwindow* window, Camera3D& camera, float deltaTime) {
    const float rotSpeed = 90.0f * deltaTime;
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) {
        camera.orbit(+rotSpeed, 0);
    }
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) {
        camera.orbit(-rotSpeed, 0);
    }
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) {
        camera.orbit(0, +rotSpeed);
    }
    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) {
        camera.orbit(0, -rotSpeed);
    }

    static std::optional<glm::dvec2> lastDragPosition;
    if (glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_MIDDLE) != GLFW_PRESS) {
        lastDragPosition.reset();
        return;
    }

    glm::dvec2 cursor;
    glfwGetCursorPos(window, &cursor.x, &cursor.y);
    if (lastDragPosition) {
        const glm::vec2 delta(cursor - *lastDragPosition);
        if (glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS || glfwGetKey(window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS) {
            camera.orbit(-0.5f * delta.x, -0.5f * delta.y);
        } else {
            camera.pan(delta.x, delta.y);
        }
    }
    lastDragPosition = cursor;
}

void scroll_callback(GLFWwindow* window, double, double yoffset) {
    auto& camera = *static_cast<Camera3D*>(glfwGetWindowUserPointer(window));
    glm::dvec2 cursor;
    glfwGetCursorPos(window, &cursor.x, &cursor.y);
    camera.zoomToCursor(static_cast<float>(std::pow(1.1, -yoffset)), glm::vec2(cursor));
}

int main() {
    if (!glfwInit()) {
        std::cout << "Failed to init glfw" << '\n';
        return 1;
    }

    glfwSetErrorCallback(error_callback);

    // Creating a window and context
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    GLFWwindow* window = glfwCreateWindow(1000, 600, "sketch_viewer", NULL, NULL);
    if (!window) {
        std::cout << "Window or OpenGL context creation failed" << '\n';
        glfwTerminate();
        return 1;
    }

    glfwMakeContextCurrent(window);

    gladLoadGL(glfwGetProcAddress);

    Camera3D camera;
    glfwSetWindowUserPointer(window, &camera);
    glfwSetKeyCallback(window, key_callback);
    glfwSetScrollCallback(window, scroll_callback);

    glfwSwapInterval(1); // On V-Sync

    text::TextSystem textSystem;
    //textSystem.loadFont();

    OpenGLRenderer renderer(textSystem);
    if (!renderer.init()) {
        std::cout << "Failed to init renderer\n";
        return -1;
    }

    RenderScene scene;
    const LayerId geometry = scene.createLayer({.order = 10});
    const LayerId markers = scene.createLayer({.order = 20, .depthMode = DepthMode::AlwaysOnTop});

    Edge edge;

    edge.start = {0, 0, 0};
    edge.end = {1, 0, 0};

    edge.style.color = {1, 0, 0, 1};
    edge.style.widthPx = 10.0f;
    edge.style.featherPx = 0.5f;
    edge.style.periodPx = 40.0f;
    edge.style.pattern = StipplePattern::CONTINUOUS;

    scene.addEdge(geometry, edge);

    edge.end = {0, 1, 0};
    edge.style.color = {0, 1, 0, 1};
    edge.style.pattern = StipplePattern::CONTINUOUS;

    scene.addEdge(geometry, edge);

    edge.end = {0, 0, 1};
    edge.style.color = {0, 0, 1, 1};
    edge.style.pattern = StipplePattern::CONTINUOUS;

    scene.addEdge(geometry, edge);

    Point point;

    point.position = {1, 0, 0};
    point.style.color = {1, 1, 1, 1};
    point.style.sizePx = 10.f;
    point.style.featherPx = 0.5f;

    scene.addPoint(markers, point);

    // Hold Space to show a 100-pixel ruler anchored to the top left of the viewport.
    const LayerId ruler = scene.createLayer({
        .order = 30,
        .visible = false,
        .depthMode = DepthMode::AlwaysOnTop,
        .space = CoordinateSpace::Screen,
    });
    Edge scale;
    scale.start = {24, 24, 0};
    scale.end = {124, 24, 0};
    scale.style.widthPx = 2.0f;
    scale.style.featherPx = 0.5f;
    scene.addEdge(ruler, scale);
    scene.addPoint(ruler, {.position = scale.start, .style = {}});
    scene.addPoint(ruler, {.position = scale.end, .style = {}});

    camera.resetToHome({});
    camera.setPerspective();

    double lastFrame = glfwGetTime();
    while (!glfwWindowShouldClose(window)) {
        int width, height, framebufferWidth, framebufferHeight;
        glfwGetWindowSize(window, &width, &height);
        glfwGetFramebufferSize(window, &framebufferWidth, &framebufferHeight);
        if (width <= 0 || height <= 0 || framebufferWidth <= 0 || framebufferHeight <= 0) {
            glfwWaitEvents();
            lastFrame = glfwGetTime();
            continue;
        }

        renderer.resize(framebufferWidth, framebufferHeight);
        camera.setViewport(width, height, static_cast<double>(framebufferWidth) / width);

        const double currentFrame = glfwGetTime();
        const float deltaTime = static_cast<float>(currentFrame - lastFrame);
        lastFrame = currentFrame;
        processCameraInput(window, camera, deltaTime);
        scene.setLayerVisible(ruler, glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS);

        renderer.render(scene.renderData(), camera);

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    renderer.shutdown();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
