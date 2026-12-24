#pragma once

#include <algorithm>

namespace metro {

/// Slow, fast, slow. 0 to 1.
inline float easeInOut(float t) {
    t = std::clamp(t, 0.f, 1.f);
    float const rest = 2 - 2 * t;
    return t < 0.5f ? 4 * t * t * t : 1 - rest * rest * rest / 2;
}

struct Spot {
    float x = 0, y = 0;
};

/// Where a tab waits while the menu is closed: just outside one side of the
/// screen (0 left, 1 right, 2 top, 3 bottom), `along` (0 to 1) of the way down it.
inline Spot outside(int side, float along, float width, float height, float screenWidth, float screenHeight) {
    float const x = (screenWidth + width) * along - width, y = (screenHeight + height) * along - height;
    switch (side) {
        case 0: return {-width, y};
        case 1: return {screenWidth, y};
        case 2: return {x, -height};
        default: return {x, screenHeight};
    }
}

} // namespace metro
