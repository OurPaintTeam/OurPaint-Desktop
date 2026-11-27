#include "IntersectionCollector.h"
namespace snap {
std::vector<SnapCandidate> IntersectionCollector::collect(const SnapRequest&,
    const core::sketch::Sketch&, const render::Camera2D&) const {
    // Implemented in the next geometry-specific pass. This empty definition keeps
    // the public collector API linkable while preserving the agreed separation.
    return {};
}
}
