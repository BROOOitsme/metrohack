#pragma once

#include <deque>
#include <string>

namespace metro {

class CpsCounter {
public:
    void click(double now);
    int current(double now); ///< clicks in the last second
    int best() const { return m_best; }
    int total() const { return m_total; }
    void reset() { *this = {}; }

private:
    void expire(double now);
    std::deque<double> m_clicks;
    int m_best = 0;
    int m_total = 0;
};

/// Accuracy is the share of frames without a would-be death. A run of
/// consecutive hit frames counts as one death.
class NoclipStats {
public:
    void markHit() { m_hitThisFrame = true; }
    void endFrame();
    void reset() { *this = {}; }

    double accuracy() const;
    int deaths() const { return m_deaths; }

    /// A limit of 0 means "no limit".
    bool exceeds(double minAccuracy, int maxDeaths) const;

private:
    long m_frames = 0;
    long m_hitFrames = 0;
    int m_deaths = 0;
    bool m_hitThisFrame = false;
    bool m_hitLastFrame = false;
};

std::string formatDuration(double seconds);             ///< 1:05.250 or 1:02:03.000
std::string formatPercent(double percent, int decimals); ///< truncates: 99.99 is never "100%"
std::string formatClock(int hour, int minute, int second, bool twelveHour);

/// Moves `current` toward `target`, covering a full 0..1 range in `duration` seconds.
float approach(float current, float target, float dt, float duration);

} // namespace metro
