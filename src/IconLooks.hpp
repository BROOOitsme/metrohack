#pragma once

#include "core/Looks.hpp"

#include <Geode/Geode.hpp>

#include <optional>

/// Icons per Gamemode, on the game's side.
namespace metro::looks {

Looks& all(); ///< what was chosen, read from the save the first time
void changed(); ///< saves the choices and shows them on the players in the level
void refresh(); ///< the same without saving
bool active();  ///< on, and something was chosen

IconType iconType(Mode mode);
int playerIndex(PlayerObject* player); ///< 0, 1, or -1 for one that is not playing
int garageIcon(Mode mode);
int chosenIcon(int player, Mode mode);

inline cocos2d::ccColor3B toCocos(Rgb c) { return {c.r, c.g, c.b}; }
inline Rgb fromCocos(cocos2d::ccColor3B c) { return {c.r, c.g, c.b}; }
/// `garage` is the number of the colour the garage has for this.
cocos2d::ccColor3B color(Paint const& paint, int garage);

struct Shown {
    cocos2d::ccColor3B first, second, glow;
    bool hasGlow = false;
    std::optional<cocos2d::ccColor3B> extra;
    bool operator==(Shown const& o) const {
        auto same = [](cocos2d::ccColor3B a, cocos2d::ccColor3B b) { return fromCocos(a) == fromCocos(b); };
        return same(first, o.first) && same(second, o.second) && same(glow, o.glow) && hasGlow == o.hasGlow &&
               extra.has_value() == o.extra.has_value() && (!extra || same(*extra, *o.extra));
    }
};
Shown shown(int player, Mode mode);
/// Colours a preview icon.
void dress(SimplePlayer* icon, Shown const& look);

void openMenu(); ///< implemented in ui/IconMenu.cpp

} // namespace metro::looks
