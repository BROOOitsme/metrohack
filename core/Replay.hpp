#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace metro {

/// Which buttons are down: [player 2?][button]. Buttons are 1 jump, 2 left, 3 right.
using HeldButtons = std::array<std::array<bool, 4>, 2>;

struct ReplayInput {
    std::uint64_t step = 0; ///< physics step it lands on
    int button = 1;
    bool down = false;
    bool player2 = false;
    bool operator==(ReplayInput const&) const = default;
};

/// Recorded button presses for one run of a level.
class Replay {
public:
    std::string level;
    int levelID = 0;
    std::uint64_t seed = 0; ///< for the game's random triggers
    int rate = 240;         ///< physics steps per second it was recorded with

    /// The game's step counter goes up by 2 each physics step, and each count has 16 places here.
    static constexpr std::uint64_t PerFrame = 32;

    std::vector<ReplayInput> const& inputs() const { return m_inputs; }
    bool empty() const { return m_inputs.empty(); }

    void clear();
    void add(ReplayInput const& input) { m_inputs.push_back(input); }
    /// Respawned at `step`: forgets everything from there on, then makes the
    /// recording agree with the buttons that are really down.
    void cut(std::uint64_t step, HeldButtons const& held);

    void rewind() { m_next = 0; }
    /// The next input due by `step`, or null. Each is returned once.
    ReplayInput const* next(std::uint64_t step);
    /// Continues from `step` and returns which buttons should be down there.
    HeldButtons seek(std::uint64_t step);
    bool finished() const { return m_next >= m_inputs.size(); }

    std::string serialize() const;
    static std::optional<Replay> parse(std::string_view text);

private:
    std::vector<ReplayInput> m_inputs;
    std::size_t m_next = 0;
};

/// Turns what the user typed into a name that is safe on disk. Never empty.
std::string safeFileName(std::string_view name);

} // namespace metro
