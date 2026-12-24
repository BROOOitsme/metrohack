#include "core/Safety.hpp"

namespace metro {

void applyPolicy(Registry& registry, bool disableCheats, Ruleset ruleset) {
    bool const block = disableCheats || ruleset == Ruleset::Competitive;
    for (auto& f : registry.all()) f.blocked = block && f.impact == Impact::Cheat;
}

void SafetyTracker::beginAttempt(bool cheatsActive, bool fromCheckpoint) {
    m_tainted = cheatsActive || (fromCheckpoint && m_tainted);
}

} // namespace metro
