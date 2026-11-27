#ifndef OURPAINT_MIDPOINT_COLLECTOR_H_
#define OURPAINT_MIDPOINT_COLLECTOR_H_
#include <vector>
#include "SnapCollectorUtils.h"
namespace snap {
class MidpointCollector {
public:
    static constexpr double kTolerancePixels = 14.0;
    std::vector<SnapCandidate> collect(const SnapRequest& request,
        const core::sketch::Sketch& sketch, const render::Camera2D& camera) const;
};
}
#endif
