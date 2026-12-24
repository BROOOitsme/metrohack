#pragma once

/// Rows that switch something MetroHack does not do itself: another installed mod, or an
/// option of the game. Both ends always show the same thing, whichever one you change.
namespace metro::linked {

void connect(); ///< once, after every mod has loaded
void update();  ///< once per frame

} // namespace metro::linked
