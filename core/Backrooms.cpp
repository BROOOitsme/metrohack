#include "core/Backrooms.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

namespace metro {

namespace {

constexpr float Pi = 3.14159265f;
constexpr int Nearest = 18; ///< the exit is at least this many steps away

/// The same number from 0 to 1 every time for the same place.
float noise(int x, int y, uint32_t seed) {
    uint32_t h = seed ^ (uint32_t(x) * 374761393u) ^ (uint32_t(y) * 668265263u);
    h = (h ^ (h >> 13)) * 1274126177u;
    h = (h ^ (h >> 16)) * 2246822519u;
    return float((h ^ (h >> 13)) & 0xffffff) / float(0x1000000);
}

struct Rgb {
    float r, g, b;
    Rgb operator*(float f) const { return {r * f, g * f, b * f}; }
};
Rgb mix(Rgb a, Rgb b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }

constexpr Rgb Haze{58, 50, 20};

Rgb wallpaper(float u, float v, uint32_t seed) {
    Rgb c{205, 184, 88};
    int const column = int(u * 32), row = int(v * 32);
    if (column % 4 == 0) c = c * 0.86f;                              // stripes
    if ((column + (row % 8 < 4 ? row % 8 : 8 - row % 8)) % 8 == 2) c = c * 0.92f; // zigzag between them
    c = c * (0.95f + 0.08f * noise(column, row, seed));
    if (v > 0.93f) c = v < 0.94f ? Rgb{90, 78, 40} : Rgb{176, 160, 100}; // skirting board
    return c;
}

/// "EXIT", three wide and five high per letter.
bool inSign(float u, float v) {
    static constexpr std::array<uint16_t, 4> letters{0b111100110100111, 0b101101010101101, 0b111010010010111, 0b111010010010010};
    int const x = int(u * 15), y = int(v * 5);
    if (x < 0 || x >= 15 || y < 0 || y >= 5 || x % 4 == 3) return false;
    return letters[size_t(x / 4)] >> (14 - (y * 3 + x % 4)) & 1;
}

/// The exit: a dark door, light around its edges and a green sign. `glows` parts ignore the dark.
Rgb door(float u, float v, bool& glows) {
    if (v > 0.07f && v < 0.2f && u > 0.28f && u < 0.72f) {
        glows = true;
        return inSign((u - 0.32f) / 0.36f, (v - 0.09f) / 0.09f) ? Rgb{230, 255, 235} : Rgb{20, 130, 60};
    }
    if (u < 0.2f || u > 0.8f || v < 0.24f) return Rgb{205, 184, 88};
    glows = u < 0.23f || u > 0.77f || v < 0.265f;
    if (glows) return {255, 250, 225};
    if (std::hypot(u - 0.7f, v - 0.62f) < 0.025f) return {190, 180, 140};
    return {52, 44, 38};
}

} // namespace

Backrooms::Backrooms(uint32_t seed) : m_seed(seed) {
    while (!findExit()) ++m_seed; // walled in: another maze
    // Look down an open way rather than at a wall.
    for (int turn = 0; turn < 4; ++turn) {
        int const dx = turn == 0 ? 1 : turn == 2 ? -1 : 0, dz = turn == 1 ? 1 : turn == 3 ? -1 : 0;
        if (isWall(1 + dx, 1 + dz)) continue;
        angle = float(turn) * Pi / 2;
        break;
    }
}

bool Backrooms::isWall(int x, int z) const {
    bool const oddX = x & 1, oddZ = z & 1;
    if (oddX && oddZ) return false;
    // Some areas are nearly empty halls.
    bool const hall = noise(x >> 3, z >> 3, m_seed ^ 0x5bd1u) < 0.35f;
    if (!oddX && !oddZ) return !hall || noise(x, z, m_seed) < 0.5f;
    return noise(x, z, m_seed) < (hall ? 0.12f : 0.4f);
}

bool Backrooms::findExit() {
    std::map<std::pair<int, int>, Spot> cameFrom;
    std::vector<Spot> frontier{{1, 1}};
    cameFrom[{1, 1}] = {1, 1};
    for (int steps = 0; steps < Nearest + 20 && !frontier.empty(); ++steps) {
        std::vector<Spot> next;
        for (auto const at : frontier) {
            for (auto const& [dx, dz] : {std::pair{1, 0}, {0, 1}, {-1, 0}, {0, -1}}) {
                Spot const to{at.x + dx, at.z + dz};
                if (isWall(to.x, to.z)) {
                    // Between two rooms, so that the door is as wide as its wall.
                    if (steps < Nearest || (to.x & 1) == (to.z & 1)) continue;
                    m_exit = to;
                    m_wayOut = {at};
                    while (m_wayOut.back() != Spot{1, 1}) m_wayOut.push_back(cameFrom[{m_wayOut.back().x, m_wayOut.back().z}]);
                    std::ranges::reverse(m_wayOut);
                    return true;
                }
                if (cameFrom.try_emplace({to.x, to.z}, at).second) next.push_back(to);
            }
        }
        frontier = std::move(next);
    }
    return false;
}

float Backrooms::light() const {
    // Mostly steady, with a short stutter now and then.
    int const moment = int(m_time * 20);
    bool const stutter = noise(moment / 30, 7, m_seed) < 0.2f;
    return stutter && noise(moment, 3, m_seed) < 0.5f ? 0.72f : 1.f;
}

void Backrooms::update(float dt, Input input) {
    if (m_escaped) return;
    dt = std::clamp(dt, 0.f, 0.1f); // a long frame must not carry you through a wall
    m_time += dt;
    angle = std::remainder(angle + 2.4f * dt * float(int(input.right) - int(input.left)), 2 * Pi);
    float const step = 2.3f * dt * (float(input.forward) - 0.6f * float(input.back));
    if (step == 0) return;
    m_walked += std::abs(step);

    constexpr float Body = 0.22f;
    auto blocked = [&](float atX, float atZ) {
        for (float const cx : {atX - Body, atX + Body}) {
            for (float const cz : {atZ - Body, atZ + Body}) {
                Spot const spot{int(std::floor(cx)), int(std::floor(cz))};
                if (spot == m_exit) m_escaped = true;
                if (isWall(spot.x, spot.z)) return true;
            }
        }
        return false;
    };
    // One direction at a time, so you slide along walls.
    float const nextX = x + std::cos(angle) * step, nextZ = z + std::sin(angle) * step;
    if (!blocked(nextX, z)) x = nextX;
    if (!blocked(x, nextZ)) z = nextZ;
}

void Backrooms::render(std::vector<uint8_t>& pixels) const {
    pixels.resize(size_t(Width) * Height * 4);
    auto put = [&](int column, int row, Rgb c) {
        auto* p = &pixels[(size_t(row) * Width + size_t(column)) * 4];
        p[0] = uint8_t(std::clamp(c.r, 0.f, 255.f)), p[1] = uint8_t(std::clamp(c.g, 0.f, 255.f));
        p[2] = uint8_t(std::clamp(c.b, 0.f, 255.f)), p[3] = 255;
    };
    float const lamp = light();
    auto lit = [&](Rgb c, float distance) { return mix(Haze * lamp, c * lamp, 1.f / (1.f + 0.035f * distance * distance)); };

    float const forwardX = std::cos(angle), forwardZ = std::sin(angle);
    constexpr float Spread = 0.75f, Scale = float(Width) / (2 * Spread); // how wide you see; pixels per unit at distance 1
    float const horizon = Height / 2.f + 2.5f * std::sin(m_walked * 7);  // your head moves as you walk

    for (int column = 0; column < Width; ++column) {
        float const side = (2 * (float(column) + 0.5f) / Width - 1) * Spread;
        float const rayX = forwardX - forwardZ * side, rayZ = forwardZ + forwardX * side;

        // From square to square until there is a wall.
        int cellX = int(std::floor(x)), cellZ = int(std::floor(z));
        float const perX = rayX == 0 ? 1e9f : std::abs(1 / rayX), perZ = rayZ == 0 ? 1e9f : std::abs(1 / rayZ);
        float toX = perX * (rayX < 0 ? x - float(cellX) : float(cellX) + 1 - x);
        float toZ = perZ * (rayZ < 0 ? z - float(cellZ) : float(cellZ) + 1 - z);
        bool alongX = true;
        for (int i = 0; i < 80; ++i) {
            alongX = toX < toZ;
            if (alongX) toX += perX, cellX += rayX < 0 ? -1 : 1;
            else toZ += perZ, cellZ += rayZ < 0 ? -1 : 1;
            if (isWall(cellX, cellZ)) break;
        }
        float const distance = std::max(alongX ? toX - perX : toZ - perZ, 0.01f);
        float const hit = alongX ? z + distance * rayZ : x + distance * rayX;
        float u = hit - std::floor(hit);
        if (alongX ? rayX < 0 : rayZ > 0) u = 1 - u; // left to right as you see it, so the sign reads right
        bool const isExit = Spot{cellX, cellZ} == m_exit;

        float const half = Scale / distance / 2;
        for (int row = 0; row < Height; ++row) {
            float const offset = float(row) + 0.5f - horizon;
            if (std::abs(offset) < half) {
                float const v = offset / (2 * half) + 0.5f;
                bool glows = false;
                Rgb c = isExit ? door(u, v, glows) : wallpaper(u, v, m_seed);
                if (!alongX) c = c * (glows ? 1.f : 0.86f); // tells corners apart
                put(column, row, glows ? c : lit(c, distance));
                continue;
            }
            float const away = Scale / 2 / std::abs(offset);
            float const atX = x + rayX * away, atZ = z + rayZ * away;
            int const squareX = int(std::floor(atX)), squareZ = int(std::floor(atZ));
            float const fx = atX - float(squareX), fz = atZ - float(squareZ);
            if (offset > 0) { // damp carpet
                float const grain = noise(int(std::floor(atX * 24)), int(std::floor(atZ * 24)), m_seed);
                float const stain = noise(int(std::floor(atX * 1.5f)), int(std::floor(atZ * 1.5f)), m_seed ^ 77u) < 0.12f ? 0.88f : 1.f;
                put(column, row, lit(Rgb{158, 138, 70} * ((0.88f + 0.16f * grain) * stain), away));
                continue;
            }
            bool const panel = (squareX & 1) && (squareZ & 1) && std::abs(fx - 0.5f) < 0.3f && std::abs(fz - 0.5f) < 0.16f;
            if (panel && noise(squareX, squareZ, m_seed ^ 99u) > 0.18f) { // a few lamps are dead
                put(column, row, mix(Rgb{255, 252, 225} * lamp, Haze, 1 - 1 / (1 + 0.012f * away * away)));
                continue;
            }
            bool const seam = std::min(std::fmod(fx * 2, 1.f), std::fmod(fz * 2, 1.f)) < 0.04f;
            put(column, row, lit(Rgb{196, 184, 128} * (seam ? 0.8f : 1.f), away));
        }
    }
}

} // namespace metro
