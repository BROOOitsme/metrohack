#pragma once

class GameObject;
class PlayLayer;
class PlayerObject;

/// Noclip's "???". The level stands still while you are in there.
namespace metro::backrooms {

inline int oneIn = 25; ///< chance for each block you noclip through

/// Noclip just saved this player. The game names no object if they are stuck in a block.
void touched(PlayLayer* play, PlayerObject* player, GameObject* object);
void enter();
void leave();
bool active();
/// Walking, and Escape to get out. Returns true if the key is taken.
bool key(int code, bool down);

} // namespace metro::backrooms
