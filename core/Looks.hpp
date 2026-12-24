#pragma once

#include <array>
#include <cstdint>
#include <span>

/// Icons per Gamemode: how each player looks in each mode. No game code here.
namespace metro::looks {

enum class Mode { Cube, Ship, Jetpack, Ball, Ufo, Wave, Robot, Spider, Swing };
inline constexpr int Modes = 9;

struct Rgb {
    std::uint8_t r = 255, g = 255, b = 255;
    bool operator==(Rgb const&) const = default;
};

/// What colours something. `Own` leaves it to the garage.
struct Paint {
    enum class Kind { Own, Palette, Rainbow, Pastel, Custom, Fade2, Fade3 };
    static constexpr float MinSeconds = 0.5f, MaxSeconds = 20;

    Kind kind = Kind::Own;
    int index = 0;     ///< in the game's list of colours, for Palette
    float seconds = 4; ///< how long the moving ones take for one round
    std::array<Rgb, 3> colors{Rgb{0, 0, 0}, Rgb{255, 125, 255}, Rgb{125, 255, 255}}; ///< Custom uses the first

    bool moves() const { return kind == Kind::Rainbow || kind == Kind::Pastel || kind == Kind::Fade2 || kind == Kind::Fade3; }
    bool operator==(Paint const&) const = default;
};

/// The colour of a paint that is neither Own nor Palette.
Rgb shade(Paint const& paint, double time);
/// `hue` counts in rounds, so 0 and 1 are both red.
Rgb fromHue(double hue, double saturation = 1, double value = 1);

/// A paint that only counts while it is switched on.
struct Override {
    bool on = false;
    Paint paint;
    bool operator==(Override const&) const = default;
};

enum class Glow { Own, Off, On };

struct ModeLook {
    int icon = 0; ///< 0 is the one from the garage
    Paint first, second, glowPaint;
    Glow glow = Glow::Own;
    Override extra; ///< the small details, white in the game
    bool operator==(ModeLook const&) const = default;
};

struct PlayerLook {
    std::array<ModeLook, Modes> modes;
    Override waveTrail, trailColor, ghost, particles, dash;
    int trail = 0, shipFire = 0, death = 0; ///< 0 is the one from the garage
    bool operator==(PlayerLook const&) const = default;
};

struct Looks {
    std::array<PlayerLook, 2> players;
    bool linked = true;  ///< Player 2 looks like Player 1
    bool swapped = true; ///< but with the two colours the other way round

    /// Whose choices this player wears.
    int source(int player) const { return linked ? 0 : player; }
    PlayerLook const& of(int player) const { return players[source(player)]; }
    /// Whether the colours of `player` are the other way round.
    bool swaps(int player) const { return player == 1 && linked && swapped; }
};

/// Where the garage shows a colour. 16 columns in groups of 4, two blocks of 3 rows, then one more row.
struct Swatch {
    int index, column, row;
};
std::span<Swatch const> swatches();

} // namespace metro::looks
