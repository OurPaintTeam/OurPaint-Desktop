#ifndef OURPAINT_INTERSECTION_COLLECTOR_H_
#define OURPAINT_INTERSECTION_COLLECTOR_H_
#include <vector>
#include "SnapCollectorUtils.h"
namespace snap {
class IntersectionCollector {
public:
    std::vector<SnapCandidate> collect(const SnapRequest& request,
        const core::sketch::Sketch& sketch, const render::Camera2D& camera) const;
};
}
#endif
