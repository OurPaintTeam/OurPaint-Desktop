#include "SnapCandidateSelector.h"
#include <algorithm>
#include <cmath>

namespace snap
{
    std::optional<SnapCandidate> SnapCandidateSelector::select(std::vector<SnapCandidate> candidates) const
    {
        candidates.erase(std::remove_if(candidates.begin(), candidates.end(), [](const SnapCandidate& c)
        {
            return c.result.empty || !std::isfinite(c.distancePixels) || c.distancePixels < 0.0;
        }), candidates.end());
        if (candidates.empty()) { return std::nullopt; }
        std::stable_sort(candidates.begin(), candidates.end(), [](const auto& a, const auto& b)
        {
            if (a.priority != b.priority) { return a.priority > b.priority; }
            return a.distancePixels < b.distancePixels;
        });
        return candidates.front();
    }
}
