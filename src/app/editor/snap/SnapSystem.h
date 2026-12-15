#ifndef OURPAINT_APP_SNAP_SYSTEM_H_
#define OURPAINT_APP_SNAP_SYSTEM_H_

#include <optional>

#include "SnapRequest.h"
#include "SnapResult.h"

class Cpu2dPicker;

namespace render {
class Camera2D;
}

namespace core::sketch {
class Sketch;
}

namespace snap {
class SnapSystem {
public:
    SnapSystem(const core::sketch::Sketch& sketch, const render::Camera2D& camera, const Cpu2dPicker& picker);

    std::optional<SnapResult> getSnapCandidates(const SnapRequest& request) const;

private:
    const core::sketch::Sketch& sketch_;
    const render::Camera2D& camera_;
    const Cpu2dPicker& picker_;
};
}  // namespace snap

#endif  // OURPAINT_APP_SNAP_SYSTEM_H_
