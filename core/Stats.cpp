#include "core/Stats.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace metro {

void CpsCounter::expire(double now) {
    while (!m_clicks.empty() && now - m_clicks.front() >= 1.0) m_clicks.pop_front();
}

void CpsCounter::click(double now) {
    expire(now);
    m_clicks.push_back(now);
    ++m_total;
    m_best = std::max(m_best, static_cast<int>(m_clicks.size()));
}

int CpsCounter::current(double now) {
    expire(now);
    return static_cast<int>(m_clicks.size());
}

void NoclipStats::endFrame() {
    ++m_frames;
    if (m_hitThisFrame) {
        ++m_hitFrames;
        if (!m_hitLastFrame) ++m_deaths;
    }
    m_hitLastFrame = m_hitThisFrame;
    m_hitThisFrame = false;
}

double NoclipStats::accuracy() const {
    if (m_frames == 0) return 100.0;
    return 100.0 * static_cast<double>(m_frames - m_hitFrames) / static_cast<double>(m_frames);
}

bool NoclipStats::exceeds(double minAccuracy, int maxDeaths) const {
    return (minAccuracy > 0 && accuracy() < minAccuracy) || (maxDeaths > 0 && m_deaths >= maxDeaths);
}

std::string formatDuration(double seconds) {
    auto ms = static_cast<long long>(std::max(0.0, seconds) * 1000.0 + 0.5);
    long long const h = ms / 3'600'000, m = ms / 60'000 % 60, s = ms / 1000 % 60;
    ms %= 1000;
    char buffer[64];
    if (h > 0) std::snprintf(buffer, sizeof buffer, "%lld:%02lld:%02lld.%03lld", h, m, s, ms);
    else std::snprintf(buffer, sizeof buffer, "%lld:%02lld.%03lld", m, s, ms);
    return buffer;
}

std::string formatPercent(double percent, int decimals) {
    decimals = std::clamp(decimals, 0, 4);
    double const scale = std::pow(10.0, decimals);
    double const shown = std::floor(std::clamp(percent, 0.0, 100.0) * scale + 1e-6) / scale;
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%.*f%%", decimals, shown);
    return buffer;
}

std::string formatClock(int hour, int minute, int second, bool twelveHour) {
    char buffer[48];
    if (twelveHour) {
        int const h = hour % 12 == 0 ? 12 : hour % 12;
        std::snprintf(buffer, sizeof buffer, "%d:%02d:%02d %s", h, minute, second, hour < 12 ? "AM" : "PM");
    } else {
        std::snprintf(buffer, sizeof buffer, "%02d:%02d:%02d", hour, minute, second);
    }
    return buffer;
}

float approach(float current, float target, float dt, float duration) {
    if (duration <= 0) return target;
    float const step = dt / duration;
    return current < target ? std::min(target, current + step) : std::max(target, current - step);
}

} // namespace metro
