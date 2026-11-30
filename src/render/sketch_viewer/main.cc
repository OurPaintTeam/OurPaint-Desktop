#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <glad/gl.h>

#include <iostream>
#include "OpenGL2dRenderer.h"

void error_callback(int error, const char* description) {
    fprintf(stderr, "Error: %s\n", description);
}

static void key_callback(GLFWwindow* window, int key, int scancode, int action, int mods) {
    if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS) {
        glfwSetWindowShouldClose(window, GLFW_TRUE);
    }
}

static void framebuffer_size_callback(GLFWwindow* window, int width, int height) {
    //glViewport(0, 0, width, height);
}

void test();
void testInit();
void shutdown();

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

    glfwSetKeyCallback(window, key_callback);
    glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);

    glfwSwapInterval(1); // On V-Sync

    render::OpenGL2dRenderer renderer;
    renderer.initialize();

    render::RenderScene scene;
    render::DrawLayer layer;
    render::LineBatch lineBatch;

    lineBatch.lines.push_back(render::Line(0, 0, 1, 1));
    lineBatch.style.color = render::Color(0, 0, 0, 1);
    layer.lineBatches.push_back(lineBatch);
    scene.layers.push_back(layer);

    render::Camera2D camera;
    camera.setCenter({0, 0});

    testInit();

    // double lastTime = glfwGetTime();
    // int nbFrames = 0;

    while (!glfwWindowShouldClose(window)) {
        // double currentTime = glfwGetTime();
        // nbFrames++;
        // if (currentTime - lastTime >= 1.0) {
        //     double fps = double(nbFrames) / (currentTime - lastTime);
        //
        //     std::string title = "FPS: " + std::to_string((int)fps);
        //     glfwSetWindowTitle(window, title.c_str());
        //
        //     nbFrames = 0;
        //     lastTime = currentTime;
        // }


        int width, height;
        glfwGetFramebufferSize(window, &width, &height);
        renderer.resize(width, height);
        camera.setViewport(width, height);


        // float& x2 = scene.layers[0].lineBatches[0].lines[0].x2;
        // float& y2 = scene.layers[0].lineBatches[0].lines[0].y2;
        // double time = glfwGetTime();
        // x2 = std::cos(time);
        // y2 = std::sin(time);

        renderer.render(scene, camera);


        test();


        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    shutdown();

    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}

#include <array>
#include <charconv>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct Vec3 {
    float x, y, z;
};

struct Mesh {
    std::vector<Vec3> vertices;
    std::vector<std::array<uint32_t, 3>> faces; // Индексы вершин (уже с 0)
};

// Пропуск пробелов и табуляций в начале string_view
constexpr std::string_view trim_left(std::string_view sv) noexcept {
    const auto pos = sv.find_first_not_of(" \t\r");
    return (pos == std::string_view::npos) ? std::string_view{} : sv.substr(pos);
}

// Быстрое извлечение следующего числа из строки
template <typename T>
bool parse_next(std::string_view& sv, T& out) noexcept {
    sv = trim_left(sv);
    if (sv.empty()) return false;

    auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), out);
    if (ec != std::errc{}) return false;

    sv.remove_prefix(ptr - sv.data());
    return true;
}

std::optional<Mesh> load_simple_obj(const std::filesystem::path& filepath) {
    std::ifstream file(filepath);
    if (!file.is_open()) {
        return std::nullopt;
    }

    Mesh mesh;
    std::string line;

    while (std::getline(file, line)) {
        std::string_view sv = trim_left(line);
        if (sv.size() < 2) continue;

        // Проверяем префикс "v " или "v\t"
        if (sv[0] == 'v' && (sv[1] == ' ' || sv[1] == '\t')) {
            sv.remove_prefix(2);
            Vec3 v{};
            if (parse_next(sv, v.x) && parse_next(sv, v.y) && parse_next(sv, v.z)) {
                mesh.vertices.push_back(v);
            }
        }
        // Проверяем префикс "f " или "f\t"
        else if (sv[0] == 'f' && (sv[1] == ' ' || sv[1] == '\t')) {
            sv.remove_prefix(2);
            uint32_t i0{}, i1{}, i2{};
            if (parse_next(sv, i0) && parse_next(sv, i1) && parse_next(sv, i2)) {
                // В .obj индексация с 1, переводим в 0-based
                mesh.faces.push_back({i0 - 1, i1 - 1, i2 - 1});
            }
        }
    }

    return mesh;
}


const char* vertexShaderSource =
    "#version 330 core\n"
    "layout (location = 0) in vec3 aPos;\n"
    "void main()\n"
    "{\n"
    "   gl_Position = vec4(aPos * 0.3, 1.0);"
    "}\0";


const char* fragmentShaderSource =
    "#version 330 core\n"
    "out vec4 FragColor;\n"

    "void main() {\n"
    "    FragColor = vec4(1.0f, 0.5f, 0.2f, 1.0f);\n"
    "}\n";

unsigned int VBO = 0;
unsigned int VAO = 0;
unsigned int EBO = 0;
unsigned int shaderProgram = 0;
size_t indexCount = 0;

void testInit() {
    auto mesh = load_simple_obj("teapot.txt");
    if (!mesh) { std::cout << "Failed to load mesh!\n"; return; }
    auto& vertices = mesh->vertices;
    auto& faces    = mesh->faces;
    indexCount = faces.size() * 3;

    glGenVertexArrays(1, &VAO);
    glBindVertexArray(VAO);

    glGenBuffers(1, &VBO);
    glBindBuffer(GL_ARRAY_BUFFER, VBO);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vec3),
                 vertices.data(), GL_STATIC_DRAW);

    glGenBuffers(1, &EBO);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, EBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, faces.size() * sizeof(faces[0]),
                 faces.data(), GL_STATIC_DRAW);

    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vec3), (void*)0);
    glEnableVertexAttribArray(0);



    unsigned int vertexShader = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vertexShader, 1, &vertexShaderSource, NULL);
    glCompileShader(vertexShader);
    unsigned int fragmentShader;
    fragmentShader = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fragmentShader, 1, &fragmentShaderSource, NULL);
    glCompileShader(fragmentShader);
    shaderProgram = glCreateProgram();
    glAttachShader(shaderProgram, vertexShader);
    glAttachShader(shaderProgram, fragmentShader);
    glLinkProgram(shaderProgram);



    glBindVertexArray(0);
}

void shutdown() {

}

void test() {
    glUseProgram(shaderProgram);
    glBindVertexArray(VAO);
    glDrawElements(GL_TRIANGLES, (GLsizei)indexCount, GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
}

