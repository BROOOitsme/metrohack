#pragma once

#include "core/Replay.hpp"
#include "core/ReplayFormat.hpp"

#include <vector>

class PlayLayer;

namespace metro {

/// Records and plays inputs. Both happen at the start of a physics step, so a
/// played input lands on exactly the step it was recorded on.
class ReplayBot {
public:
    static ReplayBot& get();

    enum class State { Idle, WaitingToRecord, Recording, WaitingToPlay, Playing };
    State state() const { return m_state; }
    char const* stateName() const;
    bool injecting() const { return m_injecting; } ///< the current input comes from us

    void switched();                     ///< Record or Play was switched on or off
    void stop() { m_state = State::Idle; m_pending.clear(); }

    /// Offers an input made by the player. True: the bot took it.
    bool capture(bool down, int button, bool player1);
    void beforeReset(bool fresh);
    void afterReset(PlayLayer* play, bool fresh);
    void step(PlayLayer* play);
    void completed();

    void save();
    void convert(ReplayFormat format);
    void load();
    void clear();
    void remove();
    void openFolder();

private:
    std::uint64_t currentStep(PlayLayer* play) const;
    void press(PlayLayer* play, ReplayInput const& input);
    void hold(PlayLayer* play, HeldButtons const& wanted);
    bool loadFile(bool quiet);

    Replay m_replay;
    State m_state = State::Idle;
    std::vector<ReplayInput> m_pending; ///< made since the last step
    std::uint64_t m_lastProgress = 0;
    int m_repeats = 0;
    bool m_injecting = false;
};

} // namespace metro
