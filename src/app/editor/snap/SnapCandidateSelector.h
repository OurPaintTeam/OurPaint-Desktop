#ifndef OURPAINT_SNAP_CANDIDATE_SELECTOR_H_
#define OURPAINT_SNAP_CANDIDATE_SELECTOR_H_
#include <optional>
#include <vector>
#include "SnapSystem.h"
namespace snap {
class SnapCandidateSelector {
public:
    std::optional<SnapCandidate> select(std::vector<SnapCandidate> candidates) const;
};
}
#endif
