#pragma once

#include "core/Feature.hpp"

namespace metro {

enum class Ruleset { Off, Competitive };

/// Forces cheats off while a ruleset or "Disable Cheats" is on, without
/// forgetting which ones the user had enabled.
void applyPolicy(Registry& registry, bool disableCheats, Ruleset ruleset);

/// Remembers whether a cheat was used at any point in the current attempt.
/// Turning the cheat off again does not clear it: only a fresh attempt does.
class SafetyTracker {
public:
    /// `fromCheckpoint`: a practice respawn continues the same run, so an
    /// earlier cheat still counts.
    void beginAttempt(bool cheatsActive, bool fromCheckpoint);
    void observe(bool cheatsActive) { m_tainted |= cheatsActive; }
    void taint() { m_tainted = true; }

    bool tainted() const { return m_tainted; }
    bool blocksProgress(bool safeMode, bool autoSafeMode) const {
        return safeMode || (autoSafeMode && m_tainted);
    }

private:
    bool m_tainted = false;
};

} // namespace metro
