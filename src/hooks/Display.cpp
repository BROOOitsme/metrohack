// Frame rate, window mode, the mouse cursor and the music's pitch.

#include "App.hpp"
#include "Screenshot.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/CCEGLView.hpp>
#include <Geode/modify/FMODAudioEngine.hpp>
#include <Geode/modify/GameManager.hpp>

#include <cmath>

using namespace geode::prelude;
using namespace metro;

namespace {

// What the game last asked for. Put back when the menu closes.
bool g_gameShowsCursor = true;
bool g_gameLocksCursor = false;
bool g_applyingCursor = false;
bool g_frameRateDirty = false;

void applyFrameRate() {
    static auto& unlock = feature("display.fps");
    static auto& limit = option("display.fps", "limit");
    static double before = 0; // the game's own interval; 0 while ours is not applied
    static int applied = 0;
    int const wanted = unlock.active() ? limit.asInt() : 0;
    if (wanted == applied && !(wanted && g_frameRateDirty)) return;
    auto* director = CCDirector::get();
    if (!applied || g_frameRateDirty) before = director->getAnimationInterval();
    g_frameRateDirty = false;
    applied = wanted;
    double const interval = wanted ? 1.0 / wanted : before;
    director->setAnimationInterval(interval);
    CCApplication::sharedApplication()->setAnimationInterval(interval);
}

void applyVerticalSync() {
    static auto& mode = option("display.sync", "mode");
    static auto& unlock = feature("display.fps");
    enum { Game, On, Off };
    static int applied = Game;
    // The game ignores any frame rate limit while V-Sync is on.
    int const wanted = mode.asInt() == Game && unlock.active() ? int(Off) : mode.asInt();
    if (wanted == applied) return;
    applied = wanted;
    bool const on = wanted == Game ? GameManager::get()->getGameVariable(GameVar::VerticalSync) : wanted == On;
    CCApplication::sharedApplication()->toggleVerticalSync(on);
}

void applyPitch() {
    static auto& shifter = feature("universal.pitch");
    static auto& pitch = option("universal.pitch", "pitch");
    static FMOD::DSP* dsp = nullptr;
    static float applied = 1.f;
    float const wanted = shifter.active() ? pitch.asFloat() : 1.f;
    if (wanted == applied) return;
    auto* engine = FMODAudioEngine::get();
    if (!engine || !engine->m_system || !engine->m_backgroundMusicChannel) return;
    applied = wanted;
    // Fails when the game rebuilt its audio since; then a new one is made.
    if (dsp && dsp->setParameterFloat(FMOD_DSP_PITCHSHIFT_PITCH, wanted) != FMOD_OK) dsp = nullptr;
    if (!dsp) {
        if (engine->m_system->createDSPByType(FMOD_DSP_TYPE_PITCHSHIFT, &dsp) != FMOD_OK) {
            dsp = nullptr;
            return;
        }
        dsp->setParameterFloat(FMOD_DSP_PITCHSHIFT_PITCH, wanted);
        engine->m_backgroundMusicChannel->addDSP(FMOD_CHANNELCONTROL_DSP_TAIL, dsp);
    }
    dsp->setBypass(wanted == 1.f);
}

void applyPriority() {
    static auto& higher = feature("universal.priority");
    static auto& level = option("universal.priority", "level");
    static int applied = THREAD_PRIORITY_NORMAL;
    int const wanted = !higher.active() ? THREAD_PRIORITY_NORMAL
        : level.asInt() == 0            ? THREAD_PRIORITY_ABOVE_NORMAL : THREAD_PRIORITY_HIGHEST;
    if (wanted != applied && SetThreadPriority(GetCurrentThread(), wanted)) applied = wanted;
}

bool keepsCursorInside() {
    static auto& lock = feature("universal.lock_cursor");
    return lock.active();
}

/// Lights up the window mode the game is in.
void showScreenMode() {
    auto* view = CCEGLView::get();
    if (!view) return;
    feature("display.fullscreen").enabled = view->getIsFullscreen() && !view->getIsBorderless();
    feature("display.borderless").enabled = view->getIsFullscreen() && view->getIsBorderless();
}

} // namespace

namespace metro {

void updateCursor() {
    auto* view = CCEGLView::get();
    if (!view) return;
    bool const open = App::get().menuOpen();
    g_applyingCursor = true;
    view->showCursor(open || g_gameShowsCursor);
    view->toggleLockCursor(!open && (g_gameLocksCursor || keepsCursorInside()));
    g_applyingCursor = false;
}

void applyDisplay() {
    applyFrameRate();
    applyVerticalSync();
    applyPitch();
    applyPriority();
    showScreenMode();
    static bool inside = false;
    if (inside != keepsCursorInside()) {
        inside = !inside;
        updateCursor();
    }
}

void switchScreenMode(bool fullscreen, bool borderless) {
    if (PlayLayer::get() || LevelEditorLayer::get()) {
        Notification::create("Leave the level first", NotificationIcon::Error)->show();
        return;
    }
    auto* view = CCEGLView::get();
    // Switching to the current mode leaves the game drawing at the wrong size.
    if (view->getIsFullscreen() == fullscreen && (!fullscreen || view->getIsBorderless() == borderless)) {
        Notification::create("Already in this mode", NotificationIcon::Info)->show();
        return;
    }
    auto* manager = GameManager::get();
    App::get().setMenuOpen(false);
    manager->setGameVariable(GameVar::WindowedMode, !fullscreen);
    manager->setGameVariable(GameVar::BorderlessFullscreen, borderless);
    // The same steps as the game's own video options.
    manager->switchScreenMode(fullscreen, borderless, manager->getGameVariable(GameVar::BorderlessFix), true);
}

} // namespace metro

class $modify(CCEGLView) {
    static void onModify(auto& self) {
        // After imgui-cocos has drawn the menu, right before the frame is shown.
        (void)self.setHookPriorityPre("cocos2d::CCEGLView::swapBuffers", Priority::VeryLate);
    }

    void swapBuffers() {
        screenshot::capture(true);
        CCEGLView::swapBuffers();
    }

    void showCursor(bool show) {
        if (!g_applyingCursor) g_gameShowsCursor = show;
        CCEGLView::showCursor(show || App::get().menuOpen());
    }

    void toggleLockCursor(bool lock) {
        if (!g_applyingCursor) g_gameLocksCursor = lock;
        CCEGLView::toggleLockCursor((lock || keepsCursorInside()) && !App::get().menuOpen());
    }
};

class $modify(GameManager) {
    void updateCustomFPS() {
        GameManager::updateCustomFPS();
        g_frameRateDirty = true; // the game just replaced our limit
    }
};

class $modify(FMODAudioEngine) {
    void update(float dt) {
        FMODAudioEngine::update(dt);
        static auto& still = feature("cosmetic.no_pulse");
        if (still.active() && PlayLayer::get()) m_pulse1 = m_pulse2 = 0.5f;
    }
    void fadeOutMusic(float duration, int channel) {
        static auto& off = feature("universal.no_fade_out");
        FMODAudioEngine::fadeOutMusic(off.active() ? 0.01f : duration, channel);
    }
};
