#include "App.hpp"
#include "ReplayBot.hpp"
#include "Screenshot.hpp"

#include <Geode/Geode.hpp>

#include <algorithm>

using namespace geode::prelude;

namespace metro {

namespace {

/// The level being played, or null while paused: resetting under the pause menu
/// would leave the two out of step.
PlayLayer* playingLayer() {
    auto* play = PlayLayer::get();
    auto* scene = CCScene::get();
    if (!play || !scene || scene->getChildByType<PauseLayer>(0)) return nullptr;
    return play;
}

void switchStartPos(int direction) {
    auto* play = playingLayer();
    if (!play || !play->m_startPosObjects) return;

    std::vector<StartPosObject*> positions;
    for (auto* object : CCArrayExt<StartPosObject*>(play->m_startPosObjects)) positions.push_back(object);
    if (positions.empty()) return;
    std::ranges::stable_sort(positions, {}, [](StartPosObject* o) { return o->getPositionX(); });

    // Slot 0 is the real start of the level, then each StartPos from left to right.
    auto const current = std::ranges::find(positions, play->m_startPosObject);
    int const slot = current == positions.end() ? 0 : static_cast<int>(current - positions.begin()) + 1;
    int const slots = static_cast<int>(positions.size()) + 1;
    int const next = (slot + direction + slots) % slots;

    play->m_startPosObject = next == 0 ? nullptr : positions[static_cast<size_t>(next - 1)];
    play->m_isTestMode = next != 0; // the game's own rule: StartPos runs do not save
    if (play->m_isPracticeMode) play->removeAllCheckpoints();
    play->resetLevelFromStart();
    // The game's own StartPos switch moves the camera right away too.
    play->updateVisibility(0);
    play->updateCamera(0);
    // For a StartPos the game starts the song in a second step. This does nothing if the song already plays.
    if (play->m_startPosObject) play->startMusic();
}

/// Only this level's own numbers. Stars, orbs and coins stay, so nothing can be earned twice.
void clearStats(GJGameLevel* level) {
    level->m_normalPercent = 0;
    level->m_newNormalPercent2 = 0;
    level->m_practicePercent = 0;
    level->m_attempts = 0;
    level->m_jumps = 0;
    level->m_clicks = 0;
    level->m_attemptTime = 0;
    level->m_bestTime = 0;
    level->m_bestPoints = 0;
}

/// Asks, then changes the level whose page is open.
void askToClear(char const* title, std::string const& what, void (*clear)(GJGameLevel*)) {
    auto* scene = CCScene::get();
    auto* page = scene ? scene->getChildByType<LevelInfoLayer>(0) : nullptr;
    if (!page || !page->m_level) {
        return Notification::create("Open the level's page first", NotificationIcon::Info)->show();
    }
    App::get().setMenuOpen(false);
    Ref<GJGameLevel> level = page->m_level;
    auto const question = fmt::format("Clear your {} in {}? This cannot be undone. "
                                      "Your stars, orbs and coins stay.", what, std::string(level->m_levelName));
    createQuickPopup(title, question, "Cancel", "Clear", [level, clear](FLAlertLayer*, bool accepted) {
        if (!accepted) return;
        clear(level);
        CCDirector::get()->replaceScene(LevelInfoLayer::scene(level, false));
    });
}

} // namespace

void registerActions(App& app) {
    app.onAction("general.menu", [] { App::get().setMenuOpen(!App::get().menuOpen()); });

    app.onAction("level.step_frame", [] { App::get().session.stepRequested = true; });
    app.onAction("level.startpos_previous", [] { switchStartPos(-1); });
    app.onAction("level.startpos_next", [] { switchStartPos(1); });
    app.onAction("level.complete", [] {
        auto* play = playingLayer();
        if (!play || play->m_hasCompletedLevel || play->m_player1->m_isDead) return;
        App::get().markInstantComplete();
        App::get().session.completing = 5; // the ending takes about a second
        play->playPlatformerEndAnimationToPos({0.f, 105.f}, false);
    });

    app.onAction("utility.restart", [] {
        if (auto* play = playingLayer()) play->resetLevel();
    });
    app.onAction("utility.practice", [] {
        if (auto* play = playingLayer()) play->togglePracticeMode(!play->m_isPracticeMode);
    });
    app.onAction("utility.settings", [] {
        auto* scene = CCScene::get();
        if (PlayLayer::get() || LevelEditorLayer::get() || !scene || scene->getChildByType<OptionsLayer>(0)) return;
        auto* options = OptionsLayer::create();
        scene->addChild(options, scene->getHighestChildZ() + 1);
        options->showLayer(false);
        App::get().setMenuOpen(false);
    });
    app.onAction("utility.options", [] {
        if (PlayLayer::get() || LevelEditorLayer::get()) return;
        App::get().setMenuOpen(false);
        OptionsLayer::create()->onOptions(nullptr); // never shown itself
    });
    app.onAction("utility.graphics", [] {
        if (PlayLayer::get() || LevelEditorLayer::get()) return;
        App::get().setMenuOpen(false);
        VideoOptionsLayer::create()->show();
    });
    app.onAction("utility.reset_volume", [] {
        auto* engine = FMODAudioEngine::get();
        engine->m_musicVolume = engine->m_sfxVolume = 1;
        if (engine->m_backgroundMusicChannel) engine->m_backgroundMusicChannel->setVolume(1);
        if (engine->m_globalChannel) engine->m_globalChannel->setVolume(1);
        Notification::create("Volume is back to 100%", NotificationIcon::Success)->show();
    });
    app.onAction("utility.uncomplete", [] { askToClear("Uncomplete Level", "progress, attempts and jumps", clearStats); });
    app.onAction("utility.attempts", [] {
        askToClear("Attempts", "attempts", [](GJGameLevel* level) { level->m_attempts = 0; });
    });
    app.onAction("utility.jumps", [] {
        askToClear("Jumps", "jumps", [](GJGameLevel* level) { level->m_jumps = 0; });
    });
    app.onAction("utility.restart_game", [] {
        App::get().setMenuOpen(false);
        createQuickPopup("Restart Game", "Save, close the game and open it again?", "Cancel", "Restart",
                         [](FLAlertLayer*, bool accepted) { if (accepted) game::restart(true); });
    });
    app.onAction("utility.crash", [] {
        App::get().setMenuOpen(false);
        createQuickPopup("Crash Game", "Close the game at once? Anything since the last save is <cr>lost</c>.", "Cancel", "Crash",
                         [](FLAlertLayer*, bool accepted) { if (accepted) TerminateProcess(GetCurrentProcess(), 1); });
    });
    app.onAction("utility.icons", [] {
        if (PlayLayer::get() || LevelEditorLayer::get()) return;
        App::get().setMenuOpen(false);
        CCDirector::get()->replaceScene(CCTransitionFade::create(0.5f, GJGarageLayer::scene()));
    });
    app.onAction("utility.resources", [] { file::openFolder(dirs::getGameDir() / "Resources"); });
    app.onAction("utility.appdata", [] { file::openFolder(dirs::getSaveDir()); });

    app.onAction("creator.hide_ui", [] {
        if (auto* ui = EditorUI::get()) ui->showUI(true); // our hook decides what that means
    });

    // Clicking the mode you are in goes back to a window.
    app.onAction("display.fullscreen", [] { switchScreenMode(!feature("display.fullscreen").enabled, false); });
    app.onAction("display.borderless", [] {
        bool const on = !feature("display.borderless").enabled;
        switchScreenMode(on, on);
    });

    app.onAction("screenshot.take", [] { screenshot::request(); });
    app.onAction("screenshot.folder", [] { screenshot::openFolder(); });

    app.onAction("replay.record", [] { ReplayBot::get().switched(); });
    app.onAction("replay.play", [] { ReplayBot::get().switched(); });
    app.onAction("replay.save", [] { ReplayBot::get().save(); });
    app.onAction("replay.to_json", [] { ReplayBot::get().convert(ReplayFormat::GdrJson); });
    app.onAction("replay.to_gdr", [] { ReplayBot::get().convert(ReplayFormat::Gdr); });
    app.onAction("replay.load", [] { ReplayBot::get().load(); });
    app.onAction("replay.clear", [] { ReplayBot::get().clear(); });
    app.onAction("replay.delete", [] { ReplayBot::get().remove(); });
    app.onAction("replay.folder", [] { ReplayBot::get().openFolder(); });
}

} // namespace metro
