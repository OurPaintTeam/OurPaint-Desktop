#ifndef OURPAINT_APP_SNAP_SYSTEM_H_
#define OURPAINT_APP_SNAP_SYSTEM_H_

#include <optional>

#include "SnapRequest.h"
#include "SnapResult.h"

class Picker;

namespace app {
class SketchProjection;
}

namespace core::sketch {
class Sketch;
}

namespace snap {
class SnapSystem {
public:
    SnapSystem(const core::sketch::Sketch& sketch, const app::SketchProjection& camera, const Picker& picker);

    std::optional<SnapResult> getSnapCandidates(const SnapRequest& request) const;

private:
    const core::sketch::Sketch& sketch_;
    const app::SketchProjection& camera_;
    const Picker& picker_;
};
}  // namespace snap

#endif  // OURPAINT_APP_SNAP_SYSTEM_H_
