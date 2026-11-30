#ifndef OURPAINT_SNAP_CANDIDATE_SELECTOR_H_
#define OURPAINT_SNAP_CANDIDATE_SELECTOR_H_

#include <optional>
#include <vector>
#include "SnapResult.h"

namespace core::sketch
{
    class Sketch;
}

namespace render
{
    class Camera2D;
}

namespace snap::resolution
{
    std::optional<SnapCandidate> selectCandidate(
        std::vector<SnapCandidate> candidates, const render::Camera2D& camera);
}
#endif
