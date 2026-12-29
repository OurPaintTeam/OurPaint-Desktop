#include "Viewer.h"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <string>

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

namespace render {
namespace {

constexpr ImGuiWindowFlags kOverlayFlags =
    ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings;

}  // namespace

bool Viewer::init() {
    if (initialized_) {
        return true;
    }
    if (!renderer_.init()) {
        std::cerr << "Failed to initialize renderer\n";
        return false;
    }

    basic_.init(textSystem_);
    camera_.setPerspective();
    resetCamera();
    glfwSwapInterval(vsync_ ? 1 : 0);
    initialized_ = true;
    return true;
}

void Viewer::run(GLFWwindow* window) {
    if (!initialized_) {
        std::cerr << "Viewer is not initialized\n";
        return;
    }

    std::uint64_t lastEdgeRevision = 0;
    while (true) {
        glfwPollEvents();
        if (glfwWindowShouldClose(window)) {
            break;
        }
        int width, height, framebufferWidth, framebufferHeight;
        glfwGetWindowSize(window, &width, &height);
        glfwGetFramebufferSize(window, &framebufferWidth, &framebufferHeight);
        if (width <= 0 || height <= 0 || framebufferWidth <= 0 || framebufferHeight <= 0 || glfwGetWindowAttrib(window, GLFW_ICONIFIED)) {
            stats_ = {};
            glfwWaitEvents();
            continue;
        }

        renderer_.resize(framebufferWidth, framebufferHeight);
        camera_.setViewport(width, height, static_cast<double>(framebufferWidth) / width);

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::GetIO().WantCaptureKeyboard) {
            glfwSetWindowShouldClose(window, GLFW_TRUE);
        }
        drawSettings();
        processCameraInput(std::min(ImGui::GetIO().DeltaTime, 0.1f));
        const RenderData& data = updateExample();
        if (data.edgeRevision != lastEdgeRevision) {
            stats_ = {};
            lastEdgeRevision = data.edgeRevision;
        }
        drawStatistics(data.edgeInstances.size());
        renderer_.render(data, camera_);
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        glfwSwapBuffers(window);
        stats_.afterSwap(glfwGetTime());
    }
}

const RenderData& Viewer::updateExample() {
    if (example_ == Example::Basic) {
        basic_.processInput();
        return basic_.renderData();
    }
    compressor_.processInput();
    return compressor_.renderData();
}

void Viewer::resetCamera() {
    orbit_ = false;
    if (example_ == Example::Basic) {
        basic_.resetCamera(camera_);
    } else {
        compressor_.resetCamera(camera_);
    }
}

void Viewer::processCameraInput(float dt) {
    const ImGuiIO& io = ImGui::GetIO();
    if (!io.WantCaptureKeyboard) {
        if (ImGui::IsKeyPressed(ImGuiKey_R, false)) {
            resetCamera();
        }
        if (example_ == Example::Compressor && ImGui::IsKeyPressed(ImGuiKey_Space, false)) {
            orbit_ = !orbit_;
        }
        const int yaw = ImGui::IsKeyDown(ImGuiKey_D) - ImGui::IsKeyDown(ImGuiKey_A);
        const int pitch = ImGui::IsKeyDown(ImGuiKey_S) - ImGui::IsKeyDown(ImGuiKey_W);
        if (yaw || pitch) {
            orbit_ = false;
            camera_.orbit(90.0f * dt * yaw, 90.0f * dt * pitch);
        }
    }
    if (!io.WantCaptureMouse) {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Middle)) {
            orbit_ = false;
            if (io.KeyShift) {
                camera_.orbit(-0.5f * io.MouseDelta.x, -0.5f * io.MouseDelta.y);
            } else {
                camera_.pan(io.MouseDelta.x, io.MouseDelta.y);
            }
        }
        if (io.MouseWheel != 0.0f) {
            camera_.zoomToCursor(std::pow(1.1f, -io.MouseWheel), {io.MousePos.x, io.MousePos.y});
        }
    }
    if (orbit_) {
        camera_.orbit(-20.0f * dt, 0.0f);
    }
}

void Viewer::drawStatistics(std::size_t edgeCount) {
    ImGui::SetNextWindowPos({ImGui::GetIO().DisplaySize.x - 12, 12}, ImGuiCond_Always, {1, 0});
    ImGui::SetNextWindowBgAlpha(0.94f);
    ImGui::Begin("Frame statistics", nullptr, kOverlayFlags | ImGuiWindowFlags_NoInputs);
    std::string count = std::to_string(edgeCount);
    for (int i = static_cast<int>(count.size()) - 3; i > 0; i -= 3) {
        count.insert(i, 1, ' ');
    }
    ImGui::TextColored({0.04f, 0.28f, 0.52f, 1}, "%s edges", count.c_str());
    ImGui::SameLine(0, 20);
    if (stats_.ms > 0.0) {
        ImGui::Text("%.1f FPS    %.2f ms", 1000.0 / stats_.ms, stats_.ms);
    } else {
        ImGui::TextUnformatted("-- FPS    -- ms");
    }
    ImGui::End();
}

void Viewer::drawSettings() {
    const ImGuiIO& io = ImGui::GetIO();
    if (!io.WantCaptureKeyboard && ImGui::IsKeyPressed(ImGuiKey_H, false)) {
        showControls_ = !showControls_;
    }
    if (!showControls_) {
        return;
    }

    ImGui::SetNextWindowPos({12, io.DisplaySize.y - 12}, ImGuiCond_Always, {0, 1});
    ImGui::SetNextWindowBgAlpha(0.94f);
    if (ImGui::Begin("Viewer controls", nullptr, kOverlayFlags)) {
        const Example previous = example_;
        if (ImGui::RadioButton("Basic", example_ == Example::Basic)) {
            example_ = Example::Basic;
        }
        ImGui::SameLine();
        if (ImGui::RadioButton("Compressor", example_ == Example::Compressor)) {
            example_ = Example::Compressor;
        }
        if (example_ != previous) {
            resetCamera();
        }
        ImGui::Separator();
        if (example_ == Example::Basic) {
            basic_.drawControls();
        } else {
            compressor_.drawControls();
            ImGui::SameLine();
            ImGui::Checkbox("Orbit [Space]", &orbit_);
        }
        ImGui::Separator();
        if (ImGui::Button("Reset [R]")) {
            resetCamera();
        }
        ImGui::SameLine();
        if (ImGui::Checkbox("VSync", &vsync_)) {
            glfwSwapInterval(vsync_ ? 1 : 0);
            stats_ = {};
        }
        ImGui::SameLine();
        ImGui::TextDisabled("H hide controls");
    }
    ImGui::End();
}

}  // namespace render
