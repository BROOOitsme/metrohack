#pragma once

#include <Geode/Geode.hpp>

/// Icon Randomiser: what the players look like in the current attempt.
namespace metro::randomLook {

inline bool active = false; ///< icons are replaced

void roll(); ///< picks new icons
cocos2d::ccColor3B color();
void apply(PlayerObject* player); ///< redraws the icon of the mode it is in

} // namespace metro::randomLook
