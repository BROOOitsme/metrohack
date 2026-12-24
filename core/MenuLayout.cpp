#include "core/MenuLayout.hpp"

namespace metro {

namespace {

using Kind = Cell::Kind;

/// Convertible from a cell or two, so the table below reads like the menu.
struct R : MenuRow {
    R(Cell only) { cells = {std::move(only)}; }
    R(Cell left, Cell right) { cells = {std::move(left), std::move(right)}; }
};

Cell item(char const* ref, std::vector<std::string> more = {}) {
    Cell cell;
    cell.ref = ref;
    cell.more = std::move(more);
    return cell;
}
Cell more(char const* ref) { auto c = item(ref); c.corner = true; return c; }
Cell left(char const* ref) { auto c = item(ref); c.leftAligned = true; return c; }
Cell centered(char const* ref) { auto c = item(ref); c.centered = true; return c; }
Cell group(char const* label, std::vector<std::string> more, bool centered = false) {
    auto cell = item("", std::move(more));
    cell.kind = Kind::Group;
    cell.label = label;
    cell.centered = centered;
    return cell;
}
Cell widget(Kind kind) {
    Cell cell;
    cell.kind = kind;
    return cell;
}
Cell missing(char const* label, char const* note = "Not in MetroHack yet.") {
    auto cell = widget(Kind::Missing);
    cell.label = label;
    cell.note = note;
    return cell;
}

constexpr char const* BuiltIn = "Geometry Dash 2.2091 already works this way.";
constexpr char const* Unclear = "Not in MetroHack: nobody has written down what it does.";
constexpr char const* OldLook = "Not in MetroHack: nobody has written down what the old look was.";
constexpr char const* NoEndScreen = "MetroHack adds nothing to the level complete screen.";
constexpr char const* NotInGame = "This has nothing to hide: MetroHack does not add what it is for.";

std::vector<MenuTab> build() {
    std::vector<MenuTab> tabs;
    auto tab = [&](char const* name, int column, std::vector<R> rows, bool scrolls = false) {
        tabs.push_back({name, column, scrolls, {rows.begin(), rows.end()}});
    };

    tab("MetroHack", 0, {
        {widget(Kind::Search), item("general.interface/auto_select")},
        missing("Language: en-GB", "MetroHack is only in English so far."),
        group("Theme", {"general.interface/theme", "general.interface/accent"}),
        group("Rulesets", {"safety.ruleset"}),
        group("Settings", {"general.menu", "utility.icons"}, true),
        {item("general.interface/scale"), item("general.interface/auto_scale")},
        item("general.interface/animations"),
        widget(Kind::Sort),
        // Hacks that only MetroHack has.
        group("Miscellaneous", {"general.interface/updates", "bypass.load_failed", "interface.hide_end_text", "interface.hide_practice"}),
    });
    tab("Keybinds", 0, {
        widget(Kind::PickKey), widget(Kind::PickHack), widget(Kind::ViewKeys), widget(Kind::RemoveKeys),
        item("general.keybinds/not_in_editor"),
    });
    tab("Speedhack", 0, {
        {item("speedhack.speed/speed"), item("speedhack.speed")},
        item("speedhack.speed/audio"),
        missing("Classic Mode", "MetroHack's speedhack always works the classic way."),
    });

    tab("Bypass", 1, {
        item("bypass.anti_kick"), item("bypass.challenge"), item("bypass.characters"), item("bypass.keymaster"),
        item("bypass.main_levels"), item("bypass.music_customizer"), item("bypass.sliders"), item("bypass.text_length"),
        item("bypass.treasure_room"), item("bypass.icons"), item("bypass.shops"), item("bypass.vaults"),
    });
    tab("Replay", 1, {
        {item("replay.record"), item("replay.play")},
        item("replay.file/name", {"replay.load", "replay.file/first"}),
        {item("replay.auto_save"), item("replay.save")},
        {item("replay.clear"), item("replay.delete")},
        group("Gameplay Options", {"replay.block_input"}),
        group("Convert (.json, .gdr)", {"replay.to_json", "replay.to_gdr"}),
        item("replay.folder"),
    });

    tab("Creator", 2, {
        item("creator.accurate_save"), item("creator.copy"), item("creator.custom_objects"),
        item("creator.default_songs"), item("creator.length"), item("creator.free_scroll"), item("creator.hide_ui"),
        item("creator.level_edit"), item("creator.editor_trails"), item("creator.no_c_mark"),
        item("creator.no_death_x"), item("creator.no_playtest_zoom"), item("creator.place_over"),
        item("creator.smooth_trail"), item("creator.toolbox"), missing("Trigger Value Bypass", BuiltIn),
        item("creator.verify"),
    });

    tab("Cosmetic", 3, {
        item("cosmetic.percentage"), item("cosmetic.ball_rotation"), missing("Classic Particles", OldLook), item("cosmetic.classic_pulse"),
        missing("Classic Wave Trail", OldLook), item("cosmetic.coin_shower"), item("cosmetic.force_ghost"),
        item("cosmetic.frozen_animations"), item("cosmetic.hide_pause_button"), item("interface.hide_pause"),
        item("cosmetic.hide_player"), item("cosmetic.random_icons"), item("cosmetic.no_camera"), item("cosmetic.no_zoom"),
        item("cosmetic.no_circles"), item("cosmetic.no_dash_fire"), item("cosmetic.no_death_effect"),
        item("cosmetic.no_text_flip"), item("cosmetic.no_end_shake"), item("cosmetic.no_ghost_trail"),
        item("cosmetic.no_glow"), item("cosmetic.no_mirror"), item("cosmetic.no_new_best"), item("cosmetic.no_orb_ring"),
        more("cosmetic.no_particles"), item("cosmetic.no_particles_classic"), item("cosmetic.no_portal_circle"),
        item("cosmetic.no_lightning"), item("cosmetic.no_pulse"), item("cosmetic.no_respawn_flash"),
        item("cosmetic.no_robot_fire"), item("cosmetic.no_shaders"), item("cosmetic.no_shake"),
        item("cosmetic.no_spider_dash"), item("cosmetic.no_swing_fire"), item("cosmetic.no_trail"),
        item("cosmetic.no_wave_pulse"), item("cosmetic.no_wave_trail"), item("cosmetic.no_trail_wave"),
        item("cosmetic.p1_on_top"), item("cosmetic.player_on_top"), item("cosmetic.total_attempts"),
        item("cosmetic.solid_wave"), item("cosmetic.startpos_camera"), item("cosmetic.stop_triggers"),
        // Below the edge of the screenshot this follows.
        item("cosmetic.wave_pulse"), item("cosmetic.wave_on_death"),
    }, true);

    tab("Level", 4, {
        item("level.practice_complete"), item("level.pause_buffering"), item("level.all_modes"), item("level.auto_clicker"),
        item("level.auto_deafen"),
        item("level.auto_kill"), item("level.music_sync"), more("level.auto_coins"), item("level.auto_practice"),
        item("level.auto_song"), missing("Auto StartPos", Unclear), item("level.click_between_frames"),
        item("level.click_between_steps"), item("level.click_on_steps"),
        item("level.checkpoint_limit"), item("level.practice_coins"), item("level.confirm_exit"),
        item("level.confirm_full_reset"), item("level.confirm_normal"), item("level.confirm_practice"),
        item("level.confirm_reset"), more("level.force_ice"), item("level.force_platformer"),
        item("level.frame_stepper", {"level.step_frame"}), item("level.hitbox_size"), left("level.complete"),
        item("level.jumpscare"), item("level.jump_hack"), item("level.mirror_speed/seconds", {"level.mirror_speed"}),
        item("level.noclip"), group("Noclip Limits", {"level.noclip/min_accuracy", "level.noclip/max_deaths"}),
        item("level.no_collision"), item("level.pause_complete"), item("level.pause_zoom"),
        missing("Practice Bug Fix", BuiltIn), item("level.practice_music"), item("level.random_seed"),
        item("level.replay_checkpoint"), item("level.respawn_time"), item("level.shipcopter"),
        item("level.hitboxes", {"level.hitbox_colors"}), more("level.hitboxes_on_death"), more("level.hitbox_trail"),
        more("level.layout"), item("level.trajectory"),
        // Below the edge of the screenshot this follows.
        item("level.triggers"), item("level.smart_startpos"),
        group("StartPos Switcher", {"level.startpos_previous", "level.startpos_next"}),
    }, true);

    tab("Status", 5, {
        group("Field Formatting", {"status.display/corner"}), item("status.display/font"),
        {item("status.display/scale"), item("status.display/opacity")}, item("status.display/hidden"),
        more("status.message"), more("status.testmode"), more("status.cheats"), more("status.fps"), more("status.cps"),
        more("status.best"), more("status.noclip_accuracy"), more("status.noclip_deaths"), more("status.attempts"),
        more("status.jumps"), more("status.percentage"), more("status.level_time"), more("status.session_time"),
        more("status.clock"), more("status.frame"), more("status.position"), more("status.velocity"), more("status.dead"),
        more("status.replay"),
    });

    tab("Universal", 6, {
        item("universal.low_volume"), item("universal.compact_lists"), item("universal.background"),
        item("universal.fast_chests"), more("universal.no_alerts"), item("universal.audio_memory"),
        item("universal.lock_cursor"), item("universal.menu_play"), item("universal.no_fade_out"),
        item("universal.no_transition"), item("universal.pitch"), item("universal.priority"), item("universal.transition"),
        item("universal.transparent_lists"),
    });
    tab("Screenshot", 6, {
        item("screenshot.take"),
        item("screenshot.output/mode", {"screenshot.output/menu", "screenshot.folder"}),
    });

    tab("Cheat Safety", 7, {
        item("safety.ruleset/preset"), centered("safety.disable_cheats"), item("safety.auto_safe_mode"),
        item("safety.safe_mode"), item("safety.popup"),
    });
    auto devTools = missing("Toggle DevTools", "Install the Geode mod DevTools. It opens with F11.");
    devTools.centered = true;
    tab("Utility", 7, {
        item("utility.restart"), item("utility.practice"), {item("utility.attempts"), item("utility.jumps")},
        item("utility.uncomplete"), item("utility.settings"), item("utility.options"), item("utility.graphics"),
        item("utility.reset_volume"), {item("utility.resources"), item("utility.appdata")},
        devTools,
        item("utility.restart_game"), item("utility.crash"),
    });

    auto fullscreen = left("display.fullscreen");
    fullscreen.corner = true;
    tab("Display", 8, {
        {item("display.fps/limit"), item("display.fps")}, {item("display.tps/rate"), item("display.tps")},
        missing("Frame Extrapolation Classic", "Use Frame Extrapolation Pro."), item("display.extrapolation"),
        group("Vertical Sync", {"display.sync"}), {item("display.lock_delta"), item("display.lock_delta/real_time")},
        left("display.borderless"), fullscreen,
    });
    tab("Interface", 8, {
        missing("Hide Endscreen Cheats", NoEndScreen), missing("Hide Endscreen Extras", NoEndScreen),
        missing("Hide Iconic (Garage)", NotInGame), missing("Hide Iconic (Pause)", NotInGame),
        missing("Hide Icon Stealer", NotInGame), missing("Hide Menu Snow", NotInGame),
        missing("Hide RobsVault Shortcut", NotInGame),
    });
    return tabs;
}

} // namespace

std::vector<MenuTab> const& menuLayout() {
    static auto const tabs = build();
    return tabs;
}

} // namespace metro
