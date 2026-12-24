#pragma once

#include <algorithm>

namespace metro {

/// Lock Delta: no frame moves the game further than `limit` seconds, so a slow frame
/// makes the game slow down instead of skip.
class FrameLock {
public:
    /// `realTime` hands the withheld time back over the next frames, so the game keeps up with the clock.
    float next(float dt, float limit, bool realTime) {
        if (!realTime) {
            m_owed = 0;
            return std::min(dt, limit);
        }
        float const wanted = dt + m_owed;
        // A quarter of the debt may go past the limit. When every frame is slow, that
        // settles where each one covers exactly its own time.
        float const step = std::min(wanted, limit + m_owed / 4);
        m_owed = std::min(wanted - step, MostOwed);
        return step;
    }

private:
    static constexpr float MostOwed = 1; // a long freeze is not worth catching up with
    float m_owed = 0;
};

} // namespace metro
