#ifndef OURPAINT_RENDER_EXAMPLES_BASIC_H_
#define OURPAINT_RENDER_EXAMPLES_BASIC_H_

#include "Camera.h"
#include "RenderScene.h"
#include "TextSystem.h"

namespace render {

class BasicExample {
public:
    void init(text::TextSystem& textSystem);
    void resetCamera(Camera& camera);
    void processInput();
    void drawControls();
    const RenderData& renderData();

private:
    RenderScene scene_;
    LayerId ruler_;
};

}  // namespace render

#endif  // OURPAINT_RENDER_EXAMPLES_BASIC_H_
