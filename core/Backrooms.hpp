#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace metro {

/// Noclip's "???": an endless maze of yellow rooms, seen in first person and drawn
/// without any help from the game. There is always a way to the exit.
class Backrooms {
public:
    static constexpr int Width = 320, Height = 180;

    struct Input {
        bool forward = false, back = false, left = false, right = false;
    };
    struct Spot {
        int x = 0, z = 0;
        bool operator==(Spot const&) const = default;
    };

    explicit Backrooms(uint32_t seed);

    void update(float dt, Input input);
    bool escaped() const { return m_escaped; } ///< walked through the exit

    /// Fills Width x Height pixels, top row first, as bytes R G B A.
    void render(std::vector<uint8_t>& pixels) const;

    bool isWall(int x, int z) const;
    Spot exit() const { return m_exit; }
    /// Open squares from the start to the one in front of the exit.
    std::vector<Spot> const& wayOut() const { return m_wayOut; }

    float x = 1.5f, z = 1.5f; ///< squares are one unit wide; you start in square (1, 1)
    float angle = 0;          ///< 0 looks along +x, in radians

private:
    bool findExit();
    float light() const;

    uint32_t m_seed;
    Spot m_exit;
    std::vector<Spot> m_wayOut;
    float m_time = 0, m_walked = 0;
    bool m_escaped = false;
};

} // namespace metro
