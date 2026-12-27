#ifndef OURPAINT_RENDER_EXAMPLES_COMPRESSOR_H_
#define OURPAINT_RENDER_EXAMPLES_COMPRESSOR_H_

#include "Camera.h"
#include "RenderData.h"

namespace render {

class CompressorExample {
public:
    void resetCamera(Camera& camera);
    void processInput();
    void drawControls();
    const RenderData& renderData();

private:
    int segments_ = 1'000'000;
    int input_ = segments_;
    RenderData data_;

    void selectCount(int count);
    void rebuild();
};

}  // namespace render

#endif  // OURPAINT_RENDER_EXAMPLES_COMPRESSOR_H_
