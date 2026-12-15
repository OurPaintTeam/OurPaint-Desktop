#ifndef OURPAINT_SNAP_CANDIDATE_SELECTOR_H_
#define OURPAINT_SNAP_CANDIDATE_SELECTOR_H_

#include <optional>
#include <vector>

#include "SnapCandidate.h"
#include "SnapPolicy.h"

namespace snap::resolution {
std::optional<SnapCandidate> selectCandidate(std::vector<SnapCandidate> candidates, const SnapPolicy& policy);
}  // namespace snap::resolution

#endif  // OURPAINT_SNAP_CANDIDATE_SELECTOR_H_
