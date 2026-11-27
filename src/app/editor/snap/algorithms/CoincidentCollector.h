#ifndef OURPAINT_COINCIDENT_COLLECTOR_H_
#define OURPAINT_COINCIDENT_COLLECTOR_H_
#include <vector>
#include "SnapCollectorUtils.h"
namespace snap {
class CoincidentCollector {
public:
    static constexpr double kSpecialPointTolerancePx = 14.0;
    static constexpr double kBodyTolerancePx = 10.0;
    std::vector<SnapCandidate> collect(const SnapRequest& request,
        const core::sketch::Sketch& sketch, const render::Camera2D& camera) const;
};
}
#endif
