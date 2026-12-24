#pragma once

#include "core/Feature.hpp"
#include "core/Layout.hpp"
#include "core/Replay.hpp"
#include "core/Safety.hpp"
#include "core/Stats.hpp"

#include <array>
#include <chrono>
#include <functional>
#include <string>
#include <unordered_map>

namespace metro {

/// The player's inner hitbox, the one blocks kill, compared to the whole one.
inline constexpr float InnerHitbox = 0.3f;

inline double now() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

bool computerSpeaksFrench(); ///< the language Windows is set to

/// Physics steps per second. 240 unless Physics TPS is on.
int physicsRate();

/// State for the level being played. Reset when a level is entered.
struct Session {
    CpsCounter cps;
    HeldButtons held{}; ///< buttons the game believes are down
    std::array<bool, 2> jumpHeld{}; ///< the same for jumping, without what the Auto Clicker does
    bool autoClicking = false;       ///< the Auto Clicker is pressing right now
    NoclipStats noclip;
    double enteredAt = 0;
    double attemptTime = 0;
    double lastHitAt = -10;       ///< drives the would-be-death flash
    bool noclipSuspended = false; ///< a noclip limit was reached this attempt
    bool stepRequested = false;   ///< frame stepper
    bool fromStart = true;           ///< this attempt began at the start, not at a checkpoint
    bool completedInstantly = false; ///< Instant Complete was used this attempt
    float completing = 0;            ///< seconds its ending may still take, even through a restart
    double simulated = 0;            ///< physics time since the level was last drawn
    double leftover = 0;             ///< how far the physics is behind the clock, at most about one step

    void enter() { *this = {}; enteredAt = now(); }
    void beginAttempt() {
        noclip.reset();
        attemptTime = 0;
        noclipSuspended = false;
        completedInstantly = false;
    }
};

class App {
public:
    static App& get();

    SafetyTracker safety;
    Session session;
    TabLayout layout;

    void load();
    void save();

    void setEnabled(Feature& feature, bool enabled);
    void trigger(Feature& feature); ///< toggle, or run the action
    void markInstantComplete();     ///< an action, so nothing else marks the attempt as cheated
    void settingsChanged();         ///< re-applies rulesets and marks the config dirty
    void layoutChanged() { m_dirty = true; }
    bool blocksProgress() const;        ///< for the attempt being played
    bool cheatedRunsAreBlocked() const; ///< whether safe mode would catch a cheated attempt

    void onAction(std::string id, std::function<void()> run) { m_actions[std::move(id)] = std::move(run); }

    std::string version() const; ///< of MetroHack, like "v0.1.0"

    bool menuOpen() const { return m_menuOpen; }
    void setMenuOpen(bool open);

    /// Lets go of every button held in the level.
    void releaseButtons();

    /// While set, the next key press is bound to this feature. Escape unbinds.
    Feature* capturingKey = nullptr;
    /// While set, the next key press becomes `chosenKey`, for the hack picked after it.
    bool choosingKey = false;
    int chosenKey = 0;
    void bind(Feature& feature, int key); ///< 0 removes its key
    bool escapeCloses = false;            ///< the search field has the keyboard, but nothing in it
    /// Returns true if the key was used and the game should not see it.
    bool keyPressed(int key, bool repeat);

private:
    bool m_menuOpen = false;
    bool m_dirty = false;
    std::unordered_map<std::string, std::function<void()>> m_actions;
};

/// Implemented in Config.cpp.
void loadConfig(Registry& registry, TabLayout& layout);
bool saveConfig(Registry& registry, TabLayout const& layout);

/// Implemented in ui/Menu.cpp.
TabLayout defaultLayout();

void registerActions(App& app);

/// Implemented in hooks/Display.cpp.
void updateCursor(); ///< shows the mouse while the menu is open
void applyDisplay(); ///< once per frame
void switchScreenMode(bool fullscreen, bool borderless);

void applyEditorLength(); ///< implemented in hooks/Editor.cpp, once per frame
void applyCheckpointLimit(); ///< implemented in hooks/PlayLayer.cpp, once per frame

std::string keyName(int key);

} // namespace metro
