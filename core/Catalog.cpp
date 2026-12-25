// Every feature MetroHack ships. Adding one means an entry here plus code in src/
// that reads it: the tests fail if either half is missing, so the menu never
// shows a switch that does nothing.
//
// When it is unclear whether something helps the player, it is tagged Cheat.

#include "core/Feature.hpp"

#include <initializer_list>

namespace metro {

namespace {

Option flag(char const* id, char const* label, bool value) {
    return {id, label, OptionType::Bool, value, value, 0, 0, {}};
}
Option integer(char const* id, char const* label, int value, int min, int max) {
    return {id, label, OptionType::Int, value, value, double(min), double(max), {}};
}
Option number(char const* id, char const* label, double value, double min, double max) {
    return {id, label, OptionType::Float, value, value, min, max, {}};
}
Option text(char const* id, char const* label, char const* value) {
    return {id, label, OptionType::Text, std::string(value), std::string(value), 0, 0, {}};
}
Option color(char const* id, char const* label, Color value) {
    return {id, label, OptionType::Color, value, value, 0, 0, {}};
}
Option choice(char const* id, char const* label, std::vector<std::string> choices) {
    double const last = double(choices.size()) - 1;
    return {id, label, OptionType::Choice, 0, 0, 0, last, std::move(choices)};
}

constexpr auto Safe = Impact::Safe;
constexpr auto Cheat = Impact::Cheat;

} // namespace

void registerCatalog(Registry& r) {
    auto add = [&r](Kind kind, char const* id, char const* name, Impact impact, char const* description,
                    std::vector<Option> options = {}, int key = 0) -> Feature& {
        Feature f;
        f.id = id;
        f.name = name;
        f.description = description;
        f.kind = kind;
        f.impact = impact;
        f.options = std::move(options);
        f.defaultKey = key;
        return r.add(std::move(f));
    };
    auto toggle = [&](char const* id, char const* name, Impact impact, char const* description,
                      std::vector<Option> options = {}) -> Feature& {
        return add(Kind::Toggle, id, name, impact, description, std::move(options));
    };
    auto action = [&](char const* id, char const* name, Impact impact, char const* description,
                      int key = 0) -> Feature& {
        return add(Kind::Action, id, name, impact, description, {}, key);
    };

    // --- General -----------------------------------------------------------
    action("general.menu", "Toggle Menu", Safe, "Opens and closes this menu.", 0x09 /* Tab */);
    add(Kind::Panel, "general.interface", "Interface", Safe, "Size, speed and colour of this menu. It never grows past the window.",
        {number("scale", "Scale {}x", 1.0, 0.5, 2.0), integer("animations", "Animations {}ms", 250, 0, 1000),
         choice("language", "Language", {"Auto", "English", "Français"}),
         choice("theme", "Theme", {"Dark", "Black", "Light"}), color("accent", "Accent", {0.00f, 0.67f, 0.66f, 1.f}),
         flag("auto_scale", "Auto Scale", true), flag("auto_select", "Auto-Select", false),
         flag("updates", "Check for updates", true)});
    add(Kind::Panel, "general.keybinds", "Keybinds", Safe, "How your keys behave.",
        {flag("not_in_editor", "Disable in Editor", true)});

    // --- Bypass ------------------------------------------------------------
    toggle("bypass.icons", "Unlock Icons", Safe,
           "Lets you pick any icon and colour. Nothing is written to your save as unlocked.");
    toggle("bypass.text_length", "Text Length", Safe, "Removes the character limit in text fields.");
    toggle("bypass.characters", "Character Filter", Safe,
           "Allows any character in text fields. Servers may still reject it.");
    toggle("bypass.main_levels", "Main Levels", Safe,
           "Opens the main levels that need secret coins. Your coins stay as they are.");
    toggle("bypass.load_failed", "Load Failed", Safe,
           "Opens main levels whose files were changed. Such a level counts as cheated.");
    toggle("bypass.treasure_room", "Treasure Room", Safe,
           "Opens the Treasure Room without the keys it asks for. What you do inside is real.");
    toggle("bypass.vaults", "Unlock Vaults", Safe,
           "Opens The Vault, the Vault of Secrets and the Chamber of Time. Your coins and diamonds stay as they are.");
    toggle("bypass.sliders", "Slider Limit", Safe,
           "Lets you drag the game's sliders past their ends. Careful with volume.");

    toggle("bypass.shops", "Unlock Shops", Safe,
           "Opens every shop in the Treasure Room without the diamonds it asks for. Things in it cost what they cost.");
    toggle("bypass.challenge", "Challenge Level", Safe,
           "Opens The Challenge in the Vault of Secrets without the 200 diamonds it asks for.");
    toggle("bypass.keymaster", "Keymaster", Safe,
           "Shows and opens the secret door beside the main levels, which leads to the Keymaster in the Basement.");
    toggle("bypass.music_customizer", "Music Customiser", Safe,
           "Lets you pick your own menu and practice song without buying the Music Customizer.");
    toggle("bypass.anti_kick", "Anti-Kick", Safe,
           "The game leaves a level by itself when it decides that the level is hacked. This lets you stay.");

    // --- Creator -----------------------------------------------------------
    toggle("creator.copy", "Copy Hack", Safe,
           "Lets you copy any level, also when its creator set a password or did not allow it. Open the level's page again after switching.");
    toggle("creator.verify", "Verify Hack", Safe,
           "Lets you upload a level you have not beaten. The level itself stays unverified.");
    toggle("creator.no_c_mark", "No C Mark", Safe,
           "Uploads your copy of a level without the C that marks it as a copy.");
    toggle("creator.level_edit", "Level Edit", Safe,
           "Adds the edit button to the pause menu of every level. You edit a copy, which appears in your created levels.");
    toggle("creator.editor_trails", "Multiple Editor Trails", Safe,
           "Keeps the trails of your earlier playtests on screen, older ones fainter.",
           {integer("kept", "Trails kept", 5, 1, 30)});
    toggle("creator.free_scroll", "Free Scroll", Safe, "Lets the editor camera leave the normal bounds.");
    toggle("creator.hide_ui", "Hide UI", Safe, "Hides the editor's buttons. Escape still pauses.");
    toggle("creator.place_over", "Place Over", Safe,
           "Lets you place the same object twice in one spot.");
    toggle("creator.smooth_trail", "Smooth Editor Trail", Safe,
           "Adds a point to the playtest trail every frame.");
    toggle("creator.toolbox", "Toolbox Button Bypass", Safe,
           "Sets how many object buttons the editor shows. Reopen the editor to apply.",
           {integer("columns", "Per row", 12, 6, 24), integer("rows", "Rows", 2, 1, 6)});

    // --- Status ------------------------------------------------------------
    toggle("creator.custom_objects", "Custom Object Bypass", Safe,
           "Saves as many custom objects as you like, each of any size. The game stops at 200, with 1000 objects each.");
    toggle("creator.accurate_save", "Accurate Save", Safe,
           "Saves exact object positions. The game rounds them to six digits.");
    toggle("creator.length", "Editor Extension", Safe, "Makes the editor 128 times longer.");
    toggle("creator.no_death_x", "No Death X", Safe, "Hides the X that marks where a playtest died.");
    toggle("creator.no_playtest_zoom", "No Playtest Zoom", Safe, "Playtesting ignores the level's zoom triggers.");
    toggle("creator.default_songs", "Default Song Bypass", Safe,
           "Adds the game's other songs after the last main level's. Players without them may hear nothing.");

    add(Kind::Panel, "status.display", "Display", Safe, "Where the status text goes and how it looks.",
        {flag("hidden", "Hide Status", false),
         choice("corner", "Corner", {"Top left", "Top right", "Bottom left", "Bottom right"}),
         choice("font", "Font", {"Inter", "Inter Bold"}),
         number("scale", "Scale {}x", 1.0, 0.5, 3.0), number("opacity", "Opacity {}x", 0.75, 0.05, 1.0)});
    toggle("status.cheats", "Cheat Indicator", Safe,
           "Green when the current attempt is clean, red once a cheat was used in it. Eclipse's indicator replaces it.")
        .enabled = true;
    toggle("status.fps", "FPS Counter", Safe, "Frames per second.", {flag("label", "Show label", true)});
    toggle("status.cps", "CPS Counter", Safe, "Clicks per second.",
           {flag("max", "Show highest", true), flag("total", "Show total", true)});
    toggle("status.percentage", "Percentage", Safe, "Progress through the level.",
           {integer("decimals", "Decimals", 2, 0, 4)});
    toggle("status.best", "Best Run", Safe, "Your saved best on this level.");
    toggle("status.attempts", "Attempts", Safe, "Attempts this session.",
           {flag("total", "Show all-time total", false)});
    toggle("status.jumps", "Jumps", Safe, "Jumps counted by the game.");
    toggle("status.noclip_accuracy", "Noclip Accuracy", Safe,
           "Share of frames where Noclip did not have to save you.");
    toggle("status.noclip_deaths", "Noclip Deaths", Safe, "Deaths Noclip prevented this attempt.");
    toggle("status.level_time", "Level Time", Safe, "Time in the current attempt.");
    toggle("status.session_time", "Session Time", Safe, "Time since you entered the level.");
    toggle("status.clock", "Clock", Safe, "Your computer's local time.",
           {flag("twelve_hour", "12-hour clock", false)});
    toggle("status.frame", "Frame Counter", Safe, "Physics frames since the attempt began.");
    toggle("status.position", "Position", Safe, "Player 1's coordinates.");
    toggle("status.velocity", "Velocity", Safe, "Player 1's speed, sideways and up.");
    toggle("status.dead", "Dead", Safe, "Says so while you are dead.");
    toggle("status.testmode", "Testmode", Safe, "Says so while you play from a StartPos, where nothing is saved.");
    toggle("status.replay", "Replay State", Safe, "Whether a replay is recording or playing.");
    toggle("status.message", "Message", Safe, "A line of your own text.",
           {text("text", "Text", "MetroHack")});

    // --- Universal ---------------------------------------------------------
    toggle("universal.no_transition", "No Transition", Safe, "Switches between menus instantly.");
    toggle("universal.transition", "Transition Customiser", Safe,
           "Changes how long the fade between menus takes.", {number("speed", "Speed", 2.0, 0.1, 10.0)});
    toggle("universal.no_fade_out", "No Music Fade Out", Safe, "Music stops at once instead of fading.");
    toggle("universal.fast_chests", "Fast Chests", Safe, "Speeds up opening a chest.",
           {number("speed", "Speed", 4.0, 1.0, 10.0)});
    toggle("universal.pitch", "Pitch Shifter", Safe,
           "Raises or lowers the music's pitch without changing its speed.", {number("pitch", "Pitch", 1.0, 0.5, 2.0)});

    toggle("universal.low_volume", "Allow Low Volume", Safe,
           "The volume sliders go all the way down. The game turns the lowest 3% into silence.");
    toggle("universal.compact_lists", "Compact Lists", Safe, "Online level lists use the small rows. Reopen the list to apply.");
    toggle("universal.transparent_lists", "Transparent Lists", Safe, "Lets the background show through lists.");
    toggle("universal.background", "Custom Background", Safe, "Your own colour behind the game's menus. Reopen the menu to apply.",
           {color("color", "Colour", {1.f, 1.f, 1.f, 1.f})});
    toggle("universal.no_alerts", "Hide Text Alerts", Safe, "Hides the short messages the game shows in the middle of the screen.");
    toggle("universal.audio_memory", "Load Audio to Memory", Safe,
           "Reads a whole song when it starts instead of piece by piece from the disk. Songs that already play stay as they are.");
    toggle("universal.lock_cursor", "Lock Cursor", Safe, "Keeps the mouse inside the game's window while this menu is closed.");
    toggle("universal.menu_play", "Main Menu Play", Safe, "Click to jump with the icon behind the main menu.");
    toggle("universal.priority", "Thread Priority", Safe, "Asks your computer to serve the game before other programs.",
           {choice("level", "Priority", {"Above normal", "High"})});

    // --- Cheat Safety -----------------------------------------------------
    toggle("safety.auto_safe_mode", "Auto Safe Mode", Safe,
           "Turns Safe Mode on for any attempt that used a cheat. Recommended.")
        .enabled = true;
    toggle("safety.safe_mode", "Safe Mode", Safe,
           "Level progress, attempts and jumps are never saved while this is on.");
    toggle("safety.popup", "Safe Mode Popup", Safe,
           "Warns before you start an online level with cheats on.");
    toggle("safety.disable_cheats", "Disable Cheats", Safe,
           "Holds every cheat off. Your choices come back when you turn this off.");
    add(Kind::Panel, "safety.ruleset", "Ruleset", Safe,
        "Competitive blocks everything MetroHack tags as a cheat. Always check the rules of the list you submit to.",
        {choice("preset", "Ruleset", {"Off", "Competitive"})});

    // --- Interface ---------------------------------------------------------
    toggle("interface.hide_pause", "Hide Pause Menu Classic", Safe,
           "Pausing shows only the level. Press Escape to carry on.");
    toggle("interface.hide_end_text", "Hide End Message", Safe,
           "Hides the random message on the level complete screen.");
    toggle("interface.hide_practice", "Hide Practice Buttons", Safe,
           "Hides the checkpoint buttons. Their keys still work.");

    // --- Display -----------------------------------------------------------
    toggle("display.fps", "Unlock FPS", Safe,
           "Sets your own frame rate limit. Turns the game's V-Sync off, unless Vertical Sync is On.",
           {integer("limit", "{} FPS", 240, 30, 1000)});
    toggle("display.tps", "Physics TPS", Cheat,
           "More physics steps per second than the game's 240. Replays only fit the rate they were recorded with.",
           {integer("rate", "{} Hz", 480, 240, 1920)});
    add(Kind::Panel, "display.sync", "Vertical Sync", Safe,
        "Matches the frame rate to your monitor. Game keeps the setting from the game's own options.",
        {choice("mode", "Vertical Sync", {"Game", "On", "Off"})});
    toggle("display.extrapolation", "Frame Extrapolation Pro", Safe,
           "Smoother motion: draws the level where it is between two physics steps. Changes nothing else.");
    toggle("display.lock_delta", "Lock Delta", Cheat,
           "When a frame takes too long, the game slows down instead of skipping ahead.",
           {integer("slowest", "Slowest FPS", 60, 10, 360), flag("real_time", "Real Time", false)});
    action("display.fullscreen", "Fullscreen", Safe, "Switches between fullscreen and a window. Not in a level.");
    action("display.borderless", "Borderless Classic", Safe,
           "Switches between a borderless window that covers the screen and a normal one. Not in a level.");

    // --- Screenshot --------------------------------------------------------
    action("screenshot.take", "Screenshot", Safe, "Takes a picture of the game.");
    add(Kind::Panel, "screenshot.output", "Screenshot output", Safe, "Where screenshots go.",
        {choice("mode", "Mode", {"Save & copy", "Copy", "Save"}), flag("menu", "Include menu & status", false)});
    action("screenshot.folder", "Open Folder", Safe, "Opens the folder with your screenshots.");

    // --- Cosmetic ----------------------------------------------------------
    toggle("cosmetic.percentage", "Accurate Percentage", Safe,
           "Shows decimals on the in-level percentage.", {integer("decimals", "Decimals", 2, 1, 4)});
    toggle("cosmetic.hide_player", "Hide Player", Safe, "Makes both icons invisible.");
    toggle("cosmetic.hide_pause_button", "Hide Pause Button", Safe,
           "Hides the pause button. Escape still pauses.");
    toggle("cosmetic.no_shake", "No Shake", Safe, "Ignores screen shake.");
    toggle("cosmetic.no_end_shake", "No End Shake", Safe, "No screen shake when you finish a level.");
    toggle("cosmetic.no_camera", "No Camera", Cheat, "Ignores triggers that move or turn the camera.");
    toggle("cosmetic.no_zoom", "No Camera Zoom", Cheat, "Ignores camera zoom triggers.");
    toggle("cosmetic.no_mirror", "No Mirror", Cheat, "Mirror portals no longer flip the screen.");
    toggle("cosmetic.no_shaders", "No Shaders", Cheat, "Turns off shader triggers.");
    toggle("cosmetic.no_glow", "No Glow", Safe,
           "Removes object glow. Re-enter the level to apply.");
    toggle("cosmetic.no_circles", "No Circle Effect", Safe,
           "Removes the expanding circles from pads, orbs and portals.");
    toggle("cosmetic.no_lightning", "No Portal Lightning", Safe,
           "Removes the lightning from size portals.");
    toggle("cosmetic.no_death_effect", "No Death Effect", Safe, "Skips the death explosion.");
    toggle("cosmetic.no_respawn_flash", "No Respawn Flash", Safe, "Skips the flash when you respawn.");
    toggle("cosmetic.no_new_best", "No New Best Popup", Safe,
           "Hides the New Best text. Your best is still saved.");
    toggle("cosmetic.no_trail", "No Trail", Safe, "Hides the regular trail.");
    toggle("cosmetic.no_ghost_trail", "No Ghost Trail", Safe,
           "Hides the afterimages made by ghost trail triggers.");
    toggle("cosmetic.no_wave_trail", "No Wave Trail", Safe, "Hides the wave trail.");
    toggle("cosmetic.solid_wave", "Solid Wave Trail", Safe, "Draws the wave trail in one solid colour, in front of everything but your icon.");
    toggle("cosmetic.wave_pulse", "Wave Pulse Size", Safe,
           "Scales how far the wave trail pulses. 0 turns pulsing off.",
           {number("scale", "Pulse", 1.0, 0.0, 10.0)});
    toggle("cosmetic.no_wave_pulse", "No Wave Pulse", Safe, "The wave trail stops pulsing to the music and stays at its thickest.");
    toggle("cosmetic.no_portal_circle", "No Portal Circle", Safe, "Hides the circle a portal makes around you.");
    toggle("cosmetic.no_particles_classic", "No Particles Classic", Safe,
           "Hides every particle effect in the whole game, menus included.");
    toggle("cosmetic.force_ghost", "Force Ghost Trail", Safe, "Leaves afterimages behind you in every level.");
    toggle("cosmetic.player_on_top", "Player on Top", Safe, "Draws you in front of every object.");
    toggle("cosmetic.random_icons", "Icon Randomiser", Safe, "A new look for every attempt. Your own icons stay chosen.",
           {flag("icons", "Icons", true), flag("colors", "Colours", true)});
    toggle("cosmetic.mode_icons", "Icons per Gamemode", Safe,
           "Another icon and other colours for each gamemode and player. Choose them with the button in the pause menu.",
           {flag("vanilla_bar", "Vanilla Progress Bar", false)})
        .enabled = true; // changes nothing until something is chosen
    toggle("cosmetic.wave_on_death", "Wave Trail on Death", Safe, "The wave trail stays when you die.");
    toggle("cosmetic.coin_shower", "Coin Shower", Safe, "Coins burst out of each coin you collect. Only for show.",
           {integer("amount", "Coins", 12, 1, 50)});
    toggle("cosmetic.no_spider_dash", "No Spider Dash", Safe, "Hides the spider teleport streak.");
    toggle("cosmetic.no_robot_fire", "No Robot Fire", Safe, "Hides the robot's jump flame.");
    toggle("cosmetic.no_swing_fire", "No Swing Fire", Safe, "Hides the swing's flames.");
    toggle("cosmetic.no_dash_fire", "No Dash Fire", Safe, "Hides the fire around a dashing player.");
    toggle("cosmetic.no_trail_wave", "No Trail Behind Wave", Safe,
           "Hides the regular trail while you are a wave.");
    toggle("cosmetic.no_particles", "No Particles", Safe, "Hides every particle effect in levels.");
    toggle("cosmetic.no_pulse", "No Pulse", Safe, "Objects stop pulsing to the music.");
    toggle("cosmetic.no_orb_ring", "No Orb Ring", Safe, "Hides the ring when you touch an orb.");
    toggle("cosmetic.frozen_animations", "Frozen Animations", Safe,
           "The robot and spider stop moving their legs.");
    toggle("cosmetic.p1_on_top", "Player 1 on Top", Safe,
           "Draws Player 1 in front of Player 2.");
    toggle("cosmetic.total_attempts", "Show Total Attempts", Safe,
           "The attempt text in the level counts every attempt you ever made.");
    toggle("cosmetic.ball_rotation", "Ball Rotation Bug", Safe,
           "Like in update 2.0: when a ball turns into a cube in the air, the cube keeps the spin of the ball until it lands.");
    toggle("cosmetic.classic_pulse", "Classic Pulse", Safe,
           "Things that pulse with the music do so on every frame. The game stops at 60 times a second.");
    toggle("cosmetic.no_text_flip", "No Do Not Flip", Safe,
           "The game's own option \"Do Not...\" turns the attempt text upside down. This keeps the text upright.");
    toggle("cosmetic.startpos_camera", "StartPos Reset Camera", Safe,
           "Every StartPos starts with a fresh camera, as if its own Reset Camera setting were on.");
    toggle("cosmetic.stop_triggers", "Stop Triggers on Death", Safe,
           "Triggers stop firing once you die.");

    // --- Level -------------------------------------------------------------
    toggle("level.noclip", "Noclip", Cheat, "Hazards and walls no longer kill you.",
           {flag("p1", "Player 1", true), flag("p2", "Player 2", true), flag("tint", "Flash on would-be death", true),
            color("tint_color", "Flash colour", {1.f, 0.15f, 0.2f, 0.25f}),
            flag("backrooms", "???", false),
            number("min_accuracy", "Accuracy limit % (0 = off)", 0, 0, 100),
            integer("max_deaths", "Death limit (0 = off)", 0, 0, 1000)});
    toggle("level.auto_clicker", "Auto Clicker", Cheat, "Clicks for you while you play.",
           {number("rate", "Clicks per second", 10, 1, 60), flag("p1", "Player 1", true), flag("p2", "Player 2", false),
            flag("holding", "Only while you hold jump", false)});
    toggle("level.auto_practice", "Auto Practice Mode", Safe, "Levels start in practice mode.");
    toggle("level.mirror_speed", "Mirror Speed on", Cheat, "How long a mirror portal takes to flip the screen. The game takes half a second.",
           {number("seconds", "Mirror Speed {}s", 0.5, 0.0, 3.0)});
    toggle("level.pause_zoom", "Pause Zoom", Safe, "While paused, zoom into the level with the mouse wheel.",
           {number("max", "Closest zoom", 6, 2, 20)});
    toggle("level.jump_hack", "Jump Hack", Cheat, "Jump again in mid-air.");
    toggle("level.hitboxes", "Show Hitboxes", Cheat, "Draws hitboxes while you play. Yours are the red square for spikes, the circle for saws, and the small blue square that must not touch a block.",
           {number("width", "Line thickness", 1.25, 0.25, 4.0)});
    toggle("level.hitboxes_on_death", "Show Hitboxes on Death", Safe, "Draws hitboxes only after you die.",
           {number("width", "Line thickness", 1.25, 0.25, 4.0)});
    toggle("level.hitbox_trail", "Show Hitboxes Trail", Safe,
           "Adds the player's past hitboxes to Show Hitboxes and Show Hitboxes on Death. Does nothing without one of them.");
    toggle("level.hitbox_colors", "Hitbox Colours", Safe, "Your own colours for every hitbox drawing.",
           {color("solid", "Solid", {0.f, 0.4f, 1.f, 1.f}), color("hazard", "Hazard", {1.f, 0.f, 0.15f, 1.f}),
            color("player", "Player", {1.f, 0.f, 0.15f, 1.f}), color("other", "Other", {0.f, 1.f, 0.25f, 1.f})});
    toggle("level.triggers", "Show Triggers", Cheat,
           "Shows the level's triggers with their editor icons. A line marks the ones you set off by passing.",
           {number("opacity", "Opacity", 0.7, 0.1, 1.0)});
    toggle("level.trajectory", "Show Trajectory", Cheat,
           "Draws where you will go if you hold, and if you let go. Moving objects are drawn as they stand now.",
           {number("seconds", "Length (seconds)", 1.0, 0.1, 3.0), number("width", "Line width", 1.5, 0.5, 5.0),
            color("hold", "Hold", {0.25f, 1.f, 0.35f, 1.f}), color("release", "Release", {1.f, 0.35f, 0.3f, 1.f}),
            flag("hitbox", "Show where you would die", true)});
    toggle("level.layout", "Show Layout", Cheat,
           "Hides decoration and stops colour changes. Re-enter the level to apply.");
    toggle("level.practice_music", "Practice Music", Safe,
           "Plays the level's own song in practice mode, in time with the level.");
    toggle("level.hitbox_size", "Hitbox Multiplier", Cheat,
           "Changes how big hitboxes really are. Re-enter the level to apply.",
           {number("hazard", "Spikes and saws", 1.5, 0.1, 5.0), number("block", "Blocks", 1.0, 0.1, 5.0)});
    toggle("level.no_collision", "No Collision", Cheat, "You pass through the kinds of object you choose.",
           {flag("hazards", "Spikes and saws", true), flag("blocks", "Blocks and slopes", false),
            flag("orbs", "Orbs and pads", false), flag("portals", "Portals", false)});
    toggle("level.force_ice", "Force Ice", Cheat, "The ground and every block are slippery, like ice. Only changes platformer levels.");
    toggle("level.shipcopter", "Shipcopter", Cheat, "Fly the swing like a ship: hold to rise, let go to fall.");
    toggle("level.auto_coins", "Auto Pickup Coins", Cheat, "Collects each coin as you pass it.");
    toggle("level.replay_checkpoint", "Replay Last Checkpoint", Safe,
           "Finishing in practice mode takes you back to the last checkpoint.");
    toggle("level.practice_complete", "0% Practice Complete", Safe,
           "A practice run from 0% to the end without a checkpoint counts as a normal completion.");
    toggle("level.jumpscare", "Jumpscare", Safe,
           "Sometimes scares you when you die, or at a moment you choose. Loud!",
           {integer("chance", "Chance (%)", 10, 1, 100), number("percent", "At percent (0 = on death)", 0, 0, 100),
            number("seconds", "Platformer: at second (0 = on death)", 0, 0, 600), flag("sound", "Sound", true)});
    toggle("level.pause_complete", "Pause During Complete", Safe, "Lets you pause while a level is ending.");
    toggle("level.all_modes", "All Modes Platformer", Cheat,
           "Wave and swing work in platformer levels. The game normally skips their portals.");
    toggle("level.music_sync", "Auto Music Sync", Safe,
           "Puts the song back in time with the level when they drift apart. Not in levels that change the song.",
           {integer("tolerance", "Allowed drift (ms)", 80, 40, 1000)});
    toggle("level.pause_buffering", "Allow Pause Buffering", Cheat,
           "Pause as often and as quickly as you like. The game normally blocks that.");
    toggle("level.practice_coins", "Collect Coins In Practice", Cheat, "Lets you pick up coins in practice mode.");
    toggle("level.random_seed", "Random Seed", Cheat,
           "Random triggers make the same choices in every attempt.", {integer("seed", "Seed", 1, 1, 1000000)});
    toggle("level.force_platformer", "Force Platformer", Cheat,
           "Plays every level as a platformer. Re-enter the level to apply.");
    toggle("level.respawn_time", "Respawn Time", Safe, "Sets how long you wait after dying.",
           {number("seconds", "Seconds", 0.5, 0.0, 5.0)});
    toggle("level.auto_song", "Auto Song Download", Safe,
           "Downloads a missing song when you open a level's page.");
    toggle("level.frame_stepper", "Frame Stepper", Cheat,
           "Freezes the level. Press Step Frame to advance 1/240 of a second.");
    action("level.step_frame", "Step Frame", Cheat, "Advances one frame while Frame Stepper is on.",
           0x56 /* V */);
    toggle("level.auto_kill", "Auto Kill", Safe, "Ends the attempt at a set point.",
           {number("percent", "At percent (0 = off)", 0, 0, 100),
            number("seconds", "After seconds (0 = off)", 0, 0, 3600)});
    action("level.complete", "Instant Complete", Cheat,
           "Plays the level's ending right away. The attempt always counts as cheated.");
    action("level.startpos_previous", "Previous StartPos", Safe, "Moves to the StartPos before this one.",
           0x51 /* Q */);
    action("level.startpos_next", "Next StartPos", Safe, "Moves to the StartPos after this one.",
           0x45 /* E */);
    toggle("level.smart_startpos", "Smart StartPos", Safe,
           "Sets the mode, speed, size and gravity for StartPoses left on their default settings: as you had them "
           "when you last played up to there, or else by the portals before them.");
    toggle("level.checkpoint_limit", "Checkpoint Limit Bypass", Safe,
           "Keeps every checkpoint. The game drops the oldest one after 500.");
    toggle("level.auto_deafen", "Auto Deafen", Safe,
           "Deafens you in Discord late in a level. The mod AutoDeafen+ does the work, and this switches it. "
           "Levels you set up with its button in the pause menu keep their own percentages.",
           {flag("every", "Every Level", false), integer("percent", "From", 40, 0, 99),
            flag("undeafen", "Undeafen Again", false), integer("until", "Undeafen at", 95, 0, 99),
            flag("pause", "Undeafen on Pause", true), flag("startpos", "From StartPos", false),
            flag("practice", "In Practice Mode", false)});
    toggle("level.click_between_frames", "Click Between Frames", Safe,
           "Your clicks count at the exact moment you make them. The mod Click Between Frames does the work, and this switches it.",
           {flag("steps", "240 Steps Only", false), flag("safe_mode", "Its Safe Mode", false)});
    toggle("level.click_between_steps", "Click Between Steps", Safe,
           "The game's own option: clicks count between two physics steps.");
    toggle("level.click_on_steps", "Click on Steps", Safe,
           "The game's own option: clicks count on every physics step, whatever your frame rate.");
    toggle("level.confirm_exit", "Confirm Exit", Safe, "Asks before leaving a level.");
    toggle("level.confirm_reset", "Confirm Reset", Safe, "Asks before Restart in the pause menu.");
    toggle("level.confirm_full_reset", "Confirm Full Reset", Safe,
           "Asks before Restart from the beginning in the pause menu.");
    toggle("level.confirm_practice", "Confirm Practice", Safe, "Asks before entering practice mode.");
    toggle("level.confirm_normal", "Confirm Normal", Safe, "Asks before leaving practice mode.");

    // --- Speedhack ---------------------------------------------------------
    toggle("speedhack.speed", "Enabled", Cheat, "Runs the whole game faster or slower.",
           {number("speed", "Speed {}x", 1.0, 0.05, 10.0), flag("audio", "Speedhack Audio", true)});

    // --- Utility -----------------------------------------------------------
    action("utility.restart", "Restart Level", Safe, "Starts a new attempt.", 0x52 /* R */);
    action("utility.practice", "Practice Mode", Safe, "Switches practice mode on or off.");
    action("utility.settings", "Settings", Safe, "Opens the game's settings. Not in a level.");
    action("utility.uncomplete", "Uncomplete Level", Safe,
           "On a level's page: clears your progress, attempts and jumps in it. Asks first.");
    action("utility.attempts", "Attempts", Safe, "On a level's page: sets its attempts back to 0. Asks first.");
    action("utility.jumps", "Jumps", Safe, "On a level's page: sets its jumps back to 0. Asks first.");
    action("utility.options", "Options", Safe, "Opens the game's list of extra options. Not in a level.");
    action("utility.graphics", "Graphics", Safe, "Opens the game's video options. Not in a level.");
    action("utility.reset_volume", "Reset Volume", Safe, "Music and sound effects go back to 100%.");
    action("utility.restart_game", "Restart Game", Safe, "Saves, closes the game and opens it again. Asks first.");
    action("utility.crash", "Crash Game", Safe, "Closes the game at once, without saving. Asks first.");
    action("utility.icons", "Icon Kit", Safe, "Opens the icon kit. Not in a level.");
    action("utility.resources", "Resources", Safe, "Opens the game's Resources folder.");
    action("utility.appdata", "AppData", Safe, "Opens the folder with your save files.");

    // --- Replay ------------------------------------------------------------
    toggle("replay.record", "Record", Safe,
           "Records your inputs, starting with the next attempt from the beginning. Practice checkpoints work.");
    toggle("replay.play", "Play", Cheat,
           "Plays the recording, starting with the next attempt.");
    toggle("replay.block_input", "Block Player Input", Safe, "Ignores your own clicks while a replay plays.")
        .enabled = true;
    add(Kind::Panel, "replay.file", "Replay file", Safe, "The name used by Save, Load, Convert and Delete.",
        {text("name", "Filename", ""), integer("first", "Other bots start at frame", 1, 0, 1)});
    toggle("replay.auto_save", "Auto-save", Safe,
           "Saves the recording when you finish the level. Never replaces an older file.")
        .enabled = true;
    action("replay.save", "Save", Safe, "Saves the recording under the filename above.");
    action("replay.load", "Load", Safe, "Loads the file with the filename above. Also reads .gdr, .gdr2 and .json files from other bots.");
    action("replay.to_json", "Convert to .json", Safe, "Saves the recording in a text format other bots can read.");
    action("replay.to_gdr", "Convert to .gdr", Safe, "Saves the recording in the format most bots share.");
    action("replay.clear", "Clear & New", Safe, "Forgets the recording in memory. Saved files stay.");
    action("replay.delete", "Delete", Safe, "Deletes the file with the filename above, after asking.");
    action("replay.folder", "Open Folder", Safe, "Opens the folder with your replays.");
}

} // namespace metro
