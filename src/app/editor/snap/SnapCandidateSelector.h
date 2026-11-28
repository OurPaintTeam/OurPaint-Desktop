#ifndef OURPAINT_SNAP_CANDIDATE_SELECTOR_H_
#define OURPAINT_SNAP_CANDIDATE_SELECTOR_H_

#include <optional>
#include <vector>

#include "SnapSystem.h"

namespace snap::resolution {

// Selects the highest-priority candidate and merges conditions at the same point.
std::optional<SnapCandidate> selectCandidate(std::vector<SnapCandidate> candidates);

} // namespace snap::resolution

#endif // OURPAINT_SNAP_CANDIDATE_SELECTOR_H_
