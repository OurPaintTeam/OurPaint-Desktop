#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <glad/gl.h>

#include <cstdio>

#include "Viewer.h"
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

namespace {

void error_callback(int, const char* description) { std::fprintf(stderr, "Error: %s\n", description); }

}  // namespace

int main() {
    glfwSetErrorCallback(error_callback);
    if (!glfwInit()) {
        return 1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    GLFWwindow* window = glfwCreateWindow(1280, 720, "OurPaint Render Viewer", nullptr, nullptr);
    if (!window) {
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    if (!gladLoadGL(glfwGetProcAddress)) {
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().Fonts->AddFontDefaultVector();
    ImGui::StyleColorsLight();
    ImGui::GetStyle().FontSizeBase = 18.0f;

    int result = 1;
    if (ImGui_ImplGlfw_InitForOpenGL(window, true)) {
        if (ImGui_ImplOpenGL3_Init("#version 330 core")) {
            if (render::Viewer viewer; viewer.init()) {
                viewer.run(window);
                result = 0;
            }
            ImGui_ImplOpenGL3_Shutdown();
        }
        ImGui_ImplGlfw_Shutdown();
    }
    ImGui::DestroyContext();

    glfwDestroyWindow(window);
    glfwTerminate();
    return result;
}
