#include "core/StartPos.hpp"

namespace metro {

bool applyPortal(StartState& s, int objectID) {
    switch (objectID) {
        case 12: s.mode = 0; break;
        case 13: s.mode = 1; break;
        case 47: s.mode = 2; break;
        case 111: s.mode = 3; break;
        case 660: s.mode = 4; break;
        case 745: s.mode = 5; break;
        case 1331: s.mode = 6; break;
        case 1933: s.mode = 7; break;

        case 200: s.speed = 1; break;
        case 201: s.speed = 0; break;
        case 202: s.speed = 2; break;
        case 203: s.speed = 3; break;
        case 1334: s.speed = 4; break;

        case 10: s.flipped = false; break;
        case 11: s.flipped = true; break;
        case 2926: s.flipped = !s.flipped; break;

        case 99: s.mini = false; break;
        case 101: s.mini = true; break;
        case 45: s.mirrored = true; break;
        case 46: s.mirrored = false; break;
        case 286: s.dual = true; break;
        case 287: s.dual = false; break;
        default: return false;
    }
    return true;
}

StartState stateAt(StartState state, std::vector<Portal> const& portals, float x) {
    for (auto const& portal : portals) {
        if (portal.x >= x) break;
        applyPortal(state, portal.objectID);
    }
    return state;
}

Centre centreAt(StartState const& state, std::vector<Portal> const& portals, float x) {
    Centre last;
    for (int i = 0; i < static_cast<int>(portals.size()) && portals[i].x < x; ++i) {
        switch (portals[i].objectID) {
            case 12: case 13: case 47: case 111: case 660: case 745: case 1331: case 1933: last.mode = i; break;
            case 286: case 287: last.dual = i; break;
            default: break;
        }
    }
    StartState reached;
    if (last.mode >= 0) applyPortal(reached, portals[last.mode].objectID);
    if (reached.mode != state.mode) last.mode = -1;
    if (!state.dual || (last.dual >= 0 && portals[last.dual].objectID != 286)) last.dual = -1;
    return last;
}

StartState bestState(StartState own, StartState const* played, StartState level, std::vector<Portal> const& portals, float x) {
    if (own != StartState{}) return own;
    return played ? *played : stateAt(level, portals, x);
}

} // namespace metro
