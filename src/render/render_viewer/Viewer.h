#ifndef OURPAINT_RENDER_VIEWER_H_
#define OURPAINT_RENDER_VIEWER_H_

#include <cstddef>

#include "OpenGLRenderer.h"
#include "Camera.h"
#include "TextSystem.h"
#include "examples/BasicExample.h"
#include "examples/CompressorExample.h"

struct GLFWwindow;

namespace render {

struct FrameStats {
    double start = 0.0;
    int frames = 0;
    double ms = 0.0;

    // Sample complete frames, including the buffer swap. Skip the initial upload after a rebuild.
    void afterSwap(double now) {
        if (start == 0.0) {
            start = now;
            return;
        }
        ++frames;
        if (now - start >= 0.5) {
            ms = (now - start) * 1000.0 / frames;
            frames = 0;
            start = now;
        }
    }
};

class Viewer {
public:
    bool init();
    void run(GLFWwindow* window);

private:
    enum class Example { Basic, Compressor };

    text::TextSystem textSystem_;
    OpenGLRenderer renderer_{textSystem_};
    Camera camera_;

    Example example_ = Example::Basic;
    BasicExample basic_;
    CompressorExample compressor_;

    FrameStats stats_;
    bool showControls_ = true;
    bool vsync_ = false;
    bool orbit_ = false;
    bool initialized_ = false;

    void resetCamera();
    void processCameraInput(float dt);
    const RenderData& updateExample();
    void drawStatistics(std::size_t edgeCount);
    void drawSettings();
};

}  // namespace render

#endif  // OURPAINT_RENDER_VIEWER_H_
