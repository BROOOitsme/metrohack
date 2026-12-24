#pragma once

#include <vector>

namespace metro {

/// What a StartPos sets the player to. The numbers are the game's own.
struct StartState {
    int mode = 0;  ///< 0 cube, 1 ship, 2 ball, 3 UFO, 4 wave, 5 robot, 6 spider, 7 swing
    int speed = 0; ///< 0 normal, 1 slow, 2 fast, 3 faster, 4 fastest
    bool mini = false;
    bool dual = false;
    bool flipped = false;
    bool mirrored = false;
    bool operator==(StartState const&) const = default;
};

struct Portal {
    float x = 0;
    int objectID = 0;
};

/// Which portals the floor and ceiling are placed around, as places in the list of portals. -1 for none.
struct Centre {
    int mode = -1;
    int dual = -1;
    bool operator==(Centre const&) const = default;
};

/// Applies one portal. False, with nothing changed, if the object is not a portal we know.
bool applyPortal(StartState& state, int objectID);

/// The state after every portal left of `x`. `portals` must be sorted by x.
StartState stateAt(StartState start, std::vector<Portal> const& portals, float x);

/// The portals that led to `state` at `x`, if the last ones before it fit that state.
Centre centreAt(StartState const& state, std::vector<Portal> const& portals, float x);

/// What a StartPos at `x` should start with. Settings someone chose stay: a new StartPos has the defaults.
/// Then comes how the player really got there (`played`, may be null), and only then a guess by portals.
StartState bestState(StartState own, StartState const* played, StartState level, std::vector<Portal> const& portals, float x);

} // namespace metro
