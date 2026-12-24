#include "App.hpp"

#include <Geode/Geode.hpp>
#include <imgui-cocos.hpp>

#include <utility>

using namespace geode::prelude;

namespace metro {

bool computerSpeaksFrench() { return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_FRENCH; }

App& App::get() {
    static App instance;
    return instance;
}

std::string App::version() const { return Mod::get()->getVersion().toVString(); }

void App::load() {
    layout = defaultLayout();
    loadConfig(registry(), layout);
    registerActions(*this);
    // These act on a run in progress; starting the game with them on makes no sense.
    for (auto* f : {&feature("replay.record"), &feature("replay.play")}) f->enabled = false;
    settingsChanged();
    m_dirty = false;
}

void App::save() {
    if (m_dirty && saveConfig(registry(), layout)) m_dirty = false;
}

void App::settingsChanged() {
    static auto& disableCheats = feature("safety.disable_cheats");
    static auto& preset = option("safety.ruleset", "preset");
    applyPolicy(registry(), disableCheats.enabled, static_cast<Ruleset>(preset.asInt()));
    // Catches a cheat switched on and off again between two frames of play.
    if (PlayLayer::get()) safety.observe(registry().anyCheatActive());
    m_dirty = true;
}

void App::setEnabled(Feature& f, bool enabled) {
    f.enabled = enabled;
    if (enabled && f.id == "replay.record") feature("replay.play").enabled = false;
    if (enabled && f.id == "replay.play") feature("replay.record").enabled = false;
    settingsChanged();
    // Some switches also need something done right away.
    if (auto it = m_actions.find(f.id); it != m_actions.end()) queueInMainThread([run = it->second] { run(); });
}

void App::trigger(Feature& f) {
    if (!f.missing.empty()) return;
    if (f.kind == Kind::Toggle) return setEnabled(f, !f.enabled);
    if (f.kind != Kind::Action || f.blocked) return;
    if (auto it = m_actions.find(f.id); it != m_actions.end()) {
        // The menu runs inside swapBuffers; scene changes belong in the main update.
        queueInMainThread([run = it->second] { run(); });
    }
}

void App::markInstantComplete() {
    safety.taint();
    session.completedInstantly = true;
}

bool App::blocksProgress() const {
    static auto& safe = feature("safety.safe_mode");
    static auto& automatic = feature("safety.auto_safe_mode");
    return safety.blocksProgress(safe.active(), automatic.active());
}

bool App::cheatedRunsAreBlocked() const {
    static auto& safe = feature("safety.safe_mode");
    static auto& automatic = feature("safety.auto_safe_mode");
    return safe.active() || automatic.active();
}

void App::setMenuOpen(bool open) {
    if (m_menuOpen == open) return;
    m_menuOpen = open;
    capturingKey = nullptr;
    choosingKey = false;
    chosenKey = 0;
    // Always visible, because the status text is drawn even with the menu closed.
    ImGuiCocos::get().setInputMode(open ? ImGuiCocos::InputMode::Blocking : ImGuiCocos::InputMode::Default);
    updateCursor();
    if (open) releaseButtons(); // the game will not see the key being let go
    else save();
}

void App::releaseButtons() {
    auto* play = PlayLayer::get();
    if (!play) return;
    auto const held = session.held; // a copy: releasing changes it
    for (size_t player = 0; player < 2; ++player) {
        for (size_t button = 1; button <= 3; ++button) {
            if (held[player][button]) play->handleButton(false, int(button), player == 0);
        }
    }
}

void App::bind(Feature& target, int key) {
    auto& menu = feature("general.menu");
    m_dirty = true;
    if (key == 0) {
        // The menu must stay reachable, so its key can be changed but not removed.
        if (&target != &menu) target.key = 0;
        return;
    }
    if (key == menu.key && &target != &menu) return;
    // One key, one feature: the newest binding wins.
    for (auto& f : registry().all()) {
        if (f.key == key) f.key = 0;
    }
    target.key = key;
}

bool App::keyPressed(int key, bool repeat) {
    static auto& menu = feature("general.menu");

    if (capturingKey) {
        if (!repeat) bind(*std::exchange(capturingKey, nullptr), key == KEY_Escape ? 0 : key);
        return true;
    }
    if (choosingKey) {
        if (repeat) return true;
        choosingKey = false;
        chosenKey = key == KEY_Escape ? 0 : key;
        return true;
    }
    if (key == menu.key) {
        if (!repeat) setMenuOpen(!m_menuOpen);
        return true;
    }
    if (m_menuOpen) {
        if (key == KEY_Escape && (!ImGui::GetIO().WantTextInput || escapeCloses)) {
            setMenuOpen(false);
            return true;
        }
        return false; // imgui-cocos takes it from here
    }
    if (CCIMEDispatcher::sharedDispatcher()->hasDelegate()) return false; // typing in a game text field

    static auto& notInEditor = option("general.keybinds", "not_in_editor");
    if (notInEditor.asBool() && LevelEditorLayer::get()) return false;

    // Outside a level only toggles respond, so R or Q still work normally in menus.
    bool const playing = PlayLayer::get() != nullptr;
    static auto& stepper = feature("level.frame_stepper");
    static auto& step = feature("level.step_frame");
    static auto& picture = feature("screenshot.take");
    for (auto& f : registry().all()) {
        if (f.key == 0 || f.key != key || f.blocked) continue;
        if (f.kind == Kind::Action && !playing && &f != &picture) continue;
        if (&f == &step && !stepper.active()) continue;
        if (repeat && &f != &step) return true;
        trigger(f);
        return true;
    }
    return false;
}

std::string keyName(int key) {
    if (key == 0) return "None";
    return Keybind(static_cast<enumKeyCodes>(key), KeyboardModifier::None).toString();
}

} // namespace metro
