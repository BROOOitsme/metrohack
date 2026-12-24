#pragma once

/// Tells other mods when MetroHack is cheating, so their cheat indicators can show it.
/// Works with Eclipse Menu and with any indicator built on Cheat API. Neither is required.
namespace metro::cheatReport {

void connect(); ///< once, after every mod has loaded
void update();  ///< once per frame

/// Whether another mod is already showing our cheats, so ours would be a second one.
bool shownElsewhere();

} // namespace metro::cheatReport
