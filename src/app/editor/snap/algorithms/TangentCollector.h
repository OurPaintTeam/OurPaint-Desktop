#ifndef OURPAINT_TANGENT_COLLECTOR_H_
#define OURPAINT_TANGENT_COLLECTOR_H_
#include <vector>
#include "SnapCollectorUtils.h"
namespace snap {
class TangentCollector {
public:
    std::vector<SnapCandidate> collect(const SnapRequest& request,
        const core::sketch::Sketch& sketch, const render::Camera2D& camera) const;
};
}
#endif
