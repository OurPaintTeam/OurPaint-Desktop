#ifndef OURPAINT_APP_SNAP_SYSTEM_H_
#define OURPAINT_APP_SNAP_SYSTEM_H_

#include <optional>
#include <vector>

#include "SnapRequest.h"
#include "SnapResult.h"
#include "SnapTypes.h"
#include "sketch/SketchTypes.h"

namespace render
{
    class Camera2D;
}

namespace core::sketch
{
    class Sketch;
}

namespace snap
{

    class SnapSystem
    {
    public:
        explicit SnapSystem(const core::sketch::Sketch& sketch, const render::Camera2D& camera);
        std::optional<SnapResult> getSnapCandidates(const SnapRequest& request) const;

    private:
        std::optional<SnapCandidate> parseRequest(const SnapRequest& request) const;
        std::optional<SnapCandidate> snapForDrawing(const SnapRequest& request) const;
        const core::sketch::Sketch& sketch_;
        const render::Camera2D& camera_;
    };
} // namespace snap
#endif
