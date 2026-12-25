#include "App.hpp"
#include "Backrooms.hpp"
#include "RandomLook.hpp"
#include "ReplayBot.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/GJGameLevel.hpp>
#include <Geode/modify/GameManager.hpp>
#include <Geode/modify/GameStatsManager.hpp>
#include <Geode/modify/LevelTools.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include <algorithm>
#include <optional>

using namespace geode::prelude;
using namespace metro;

namespace {

/// The game does not save progress for StartPos ("test mode") runs, so safe mode
/// borrows that flag for the duration of one call.
struct ScopedTestMode {
    PlayLayer* layer;
    bool previous;
    ScopedTestMode(PlayLayer* layer, bool on) : layer(layer), previous(layer->m_isTestMode) {
        if (on) layer->m_isTestMode = true;
    }
    ~ScopedTestMode() { layer->m_isTestMode = previous; }
};

bool noclipCovers(PlayLayer* layer, PlayerObject* player) {
    static auto& noclip = feature("level.noclip");
    static auto& p1 = option("level.noclip", "p1");
    static auto& p2 = option("level.noclip", "p2");
    if (!noclip.active() || App::get().session.noclipSuspended) return false;
    return player == layer->m_player2 ? p2.asBool() : p1.asBool();
}

bool g_alteredLevel = false; ///< the game would have refused to open the level

} // namespace

#ifdef GEODE_IS_WINDOWS
static_assert(GEODE_COMP_GD_VERSION == 22091, "Find the checkpoint limit again for this version.");
#endif

/// The one number in PlayLayer::storeCheckpoint that says when the oldest checkpoint goes.
void metro::applyCheckpointLimit() {
    static auto& unlimited = feature("level.checkpoint_limit");
    constexpr int Limit = 500;
    static Patch* const patch = []() -> Patch* {
        auto* address = reinterpret_cast<int*>(base::get() + 0x51655d);
        auto made = *address == Limit ? Mod::get()->patch(address, toBytes(1'000'000'000))
                                      : Result<Patch*>(Err("the game has another number there"));
        if (!made) {
            log::error("Checkpoint Limit Bypass: {}", made.unwrapErr());
            return nullptr;
        }
        (void)made.unwrap()->disable();
        return made.unwrap();
    }();
    static bool applied = false;
    if (!patch || applied == unlimited.active()) return;
    applied = unlimited.active();
    (void)(applied ? patch->enable() : patch->disable());
}

class $modify(LevelTools) {
    static bool verifyLevelIntegrity(std::string text, int id) {
        bool const intact = LevelTools::verifyLevelIntegrity(text, id);
        static auto& open = feature("bypass.load_failed");
        g_alteredLevel = !intact && open.active();
        return intact || open.active();
    }
};

class $modify(MetroPlayLayer, PlayLayer) {
    struct Fields {
        bool forceKill = false;    // let the next destroyPlayer through noclip
        bool autoKillArmed = false;
        bool showHitboxes = false; // ours, on top of the game's practice option
        bool drawing = false;      // hitboxes or trail
        bool countedPractice = false; // practice mode was hidden from the game for this ending
        bool alteredLevel = false;
        bool hidPlayers = false;
        bool hidPauseButton = false;
        bool hidPracticeButtons = false;
        std::optional<bool> gamePracticeMusic; // the game's own setting, while ours replaces it
        std::optional<std::pair<int, int>> gameOrder; // of both players, while ours replaces it
        std::array<std::optional<int>, 2> trailOrder; ///< of the wave trails, while Solid Wave Trail lifts them
        bool startedPractice = false;
        bool ghostForced = false;
        bool randomLook = false;
        double clickTimer = 0;
        std::array<bool, 2> clicking{};
    };

    bool init(GJGameLevel* level, bool dontCreateObjects) {
        auto& app = App::get();
        app.session.enter();
        app.safety.beginAttempt(registry().anyCheatActive(), false);

        g_alteredLevel = false;
        if (!enterLevel(level, dontCreateObjects)) return false;
        m_fields->alteredLevel = g_alteredLevel;
        if (g_alteredLevel) app.safety.taint(); // not the level that others have to beat
        return true;
    }

    bool enterLevel(GJGameLevel* level, bool dontCreateObjects) {
        static auto& platformer = feature("level.force_platformer");
        if (!platformer.active()) return PlayLayer::init(level, dontCreateObjects);
        // The game decides by the level's length. Only lent, so the level itself stays as it is.
        int const length = level->m_levelLength;
        level->m_levelLength = 5;
        bool const ok = PlayLayer::init(level, dontCreateObjects);
        level->m_levelLength = length;
        return ok;
    }

    void onQuit() {
        backrooms::leave();
        PlayLayer::onQuit();
        // Half a recording cannot be continued in another level.
        for (auto* f : {&feature("replay.record"), &feature("replay.play")}) {
            if (f->enabled) App::get().setEnabled(*f, false);
        }
        // Out of the level: the indicator goes back to showing only what is switched on.
        App::get().safety.beginAttempt(false, false);
    }

    void resetLevel() {
        if (std::exchange(m_fields->countedPractice, false)) {
            // Finishing in practice mode leads back to normal mode. Leaving it also restarts the level.
            m_isPracticeMode = true;
            return this->togglePracticeMode(false);
        }
        auto& app = App::get();
        bool const fromCheckpoint = m_isPracticeMode && m_checkpointArray && m_checkpointArray->count() > 0;
        bool const blocked = app.blocksProgress(); // about the attempt that just ended
        int const attempts = m_level->m_attempts.value();

        applyPracticeMusic();
        ReplayBot::get().beforeReset(!fromCheckpoint);
        PlayLayer::resetLevel();
        if (!fromCheckpoint) applySeed();
        ReplayBot::get().afterReset(this, !fromCheckpoint);

        app.session.beginAttempt();
        app.session.fromStart = !fromCheckpoint;
        app.safety.beginAttempt(registry().anyCheatActive(), fromCheckpoint);
        if (m_fields->alteredLevel) app.safety.taint();
        if (app.session.completing > 0) app.markInstantComplete(); // it still finishes this new attempt
        if (blocked || app.blocksProgress()) m_level->m_attempts = attempts;
        armAutoKill();
        m_fields->showHitboxes = false;
        updateAttemptText();
        if (!fromCheckpoint) randomizeIcons();
    }

    void togglePracticeMode(bool on) {
        applyPracticeMusic();
        PlayLayer::togglePracticeMode(on);
    }

    void addObject(GameObject* object) {
        PlayLayer::addObject(object);
        static auto& layout = feature("level.layout");
        if (layout.active()) simplify(object);
    }

    // The game says no outside practice mode, and then draws nothing.
    bool shouldDrawDebugHitboxes() { return m_fields->showHitboxes || PlayLayer::shouldDrawDebugHitboxes(); }

    /// Always, so that the way there is known when Show Hitboxes on Death needs it.
    bool shouldRecordHitboxTrail() {
        static auto& trail = feature("level.hitbox_trail");
        return trail.active() || PlayLayer::shouldRecordHitboxTrail();
    }

    bool shouldDrawHitboxTrail() {
        static auto& trail = feature("level.hitbox_trail");
        return (trail.active() && m_fields->showHitboxes) || PlayLayer::shouldDrawHitboxTrail();
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        // The game checks its own anti-cheat spike on load; it must see a real answer.
        if (object && object == m_anticheatSpike) return PlayLayer::destroyPlayer(player, object);

        auto& app = App::get();
        if (!m_fields->forceKill && noclipCovers(this, player)) {
            app.session.noclip.markHit();
            app.session.lastHitAt = now();
            backrooms::touched(this, player, object);
            return;
        }
        ScopedTestMode guard(this, app.blocksProgress());
        PlayLayer::destroyPlayer(player, object);
        applyRespawnTime();
    }

    void levelComplete() {
        static auto& again = feature("level.replay_checkpoint");
        static auto& count = feature("level.practice_complete");
        if (count.active() && m_isPracticeMode && App::get().session.fromStart) {
            // The whole run was played in one go, so the game may see it as a normal one.
            m_fields->countedPractice = true;
            m_isPracticeMode = false;
        } else if (again.active() && m_isPracticeMode && m_checkpointArray && m_checkpointArray->count() > 0) {
            // Not right here: the game is still in the middle of a step.
            runAction(CCCallFunc::create(this, callfunc_selector(PlayLayer::resetLevel)));
            return;
        }
        ScopedTestMode guard(this, App::get().blocksProgress());
        PlayLayer::levelComplete();
        App::get().session.completing = 0;
        ReplayBot::get().completed();
    }

    void showCompleteEffect() {
        PlayLayer::showCompleteEffect();
        static auto& noEndShake = feature("cosmetic.no_end_shake");
        static auto& noShake = feature("cosmetic.no_shake");
        // This one is set here directly, not through shakeCamera().
        if (noEndShake.active() || noShake.active()) m_gameState.m_cameraShakeDuration = 0;
    }

    void pauseGame(bool unfocused) {
        static auto& allow = feature("level.pause_complete");
        bool const ending = m_levelEndAnimationStarted || m_hasCompletedLevel;
        if (!allow.active() || !ending || showsEndScreen()) return PlayLayer::pauseGame(unfocused);
        // The game refuses while a level ends.
        bool const started = std::exchange(m_levelEndAnimationStarted, false);
        bool const completed = std::exchange(m_hasCompletedLevel, false);
        PlayLayer::pauseGame(unfocused);
        m_levelEndAnimationStarted = started;
        m_hasCompletedLevel = completed;
    }

    bool showsEndScreen() {
        auto* scene = CCScene::get();
        return getChildByType<EndLevelLayer>(0) || (scene && scene->getChildByType<EndLevelLayer>(0));
    }

    void commitJumps() {
        if (App::get().blocksProgress()) {
            m_jumps = 0;
            return;
        }
        PlayLayer::commitJumps();
    }

    void showNewBest(bool newReward, int orbs, int diamonds, bool demonKey, bool noRetry, bool noTitle) {
        static auto& hide = feature("cosmetic.no_new_best");
        if (hide.active()) return;
        PlayLayer::showNewBest(newReward, orbs, diamonds, demonKey, noRetry, noTitle);
    }

    void updateProgressbar() {
        PlayLayer::updateProgressbar();
        static auto& accurate = feature("cosmetic.percentage");
        static auto& decimals = option("cosmetic.percentage", "decimals");
        if (accurate.active() && m_percentageLabel && !m_isPlatformer) {
            m_percentageLabel->setString(formatPercent(getCurrentPercent(), decimals.asInt()).c_str());
        }
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        if (applyPracticeMusic() && m_isPracticeMode) switchPracticeSong();
        auto& app = App::get();
        app.safety.observe(registry().anyCheatActive());
        app.session.completing = std::max(0.f, app.session.completing - dt);

        bool const alive = m_player1 && !m_player1->m_isDead && !m_hasCompletedLevel;
        if (alive) {
            app.session.attemptTime += dt;
            updateNoclip();
            updateAutoKill();
        }
        updateAutoClicker(alive ? dt : 0);
        startPractice();
        updateGhosts();
        updatePauseZoom();
        updateHitboxes();
        updateHidden();
        updatePlayerOrder();
        updateTextFlip();
    }

    // --- helpers ---

    /// Replaces the wait the game has just started. It starts none when Auto-Retry
    /// is off or a New Best is showing, and then there is nothing to change.
    void applyRespawnTime() {
        static auto& respawn = feature("level.respawn_time");
        static auto& seconds = option("level.respawn_time", "seconds");
        constexpr int RespawnAction = 16; // the tag the game uses
        if (!respawn.active() || !getActionByTag(RespawnAction)) return;
        stopActionByTag(RespawnAction);
        auto* wait = CCSequence::create(CCDelayTime::create(seconds.asFloat()),
                                        CCCallFunc::create(this, callfunc_selector(PlayLayer::delayedResetLevel)), nullptr);
        wait->setTag(RespawnAction);
        runAction(wait);
    }

    void applySeed() {
        static auto& fixed = feature("level.random_seed");
        static auto& seed = option("level.random_seed", "seed");
        if (!fixed.active()) return;
        m_randomSeed = static_cast<uint64_t>(seed.asInt());
        GameToolbox::fast_srand(m_randomSeed);
    }

    /// True if this changed which song practice mode plays.
    bool applyPracticeMusic() {
        static auto& music = feature("level.practice_music");
        auto& original = m_fields->gamePracticeMusic;
        bool const before = m_practiceMusicSync;
        if (music.active()) {
            if (!original) original = m_practiceMusicSync;
            m_practiceMusicSync = true;
        } else if (original) {
            m_practiceMusicSync = *original;
            original.reset();
        }
        return m_practiceMusicSync != before;
    }

    /// The game only picks the song on entering practice mode, so a switch during it has to start the other one.
    void switchPracticeSong() {
        if (!m_practiceMusicSync) return playPracticeMusic();
        // Only the song: a StartPos that was used before would make the game skip this.
        auto* startPos = std::exchange(m_startPosObject, nullptr);
        startMusic();
        m_startPosObject = startPos;
    }

    /// The game sets the direction once, as the level opens.
    void updateTextFlip() {
        static auto& upright = feature("cosmetic.no_text_flip");
        if (!m_doNot || !m_attemptLabel) return;
        float const height = std::abs(m_attemptLabel->getScaleY());
        m_attemptLabel->setScaleY(upright.active() ? height : -height);
    }

    void updateAttemptText() {
        static auto& total = feature("cosmetic.total_attempts");
        if (!total.active() || !m_attemptLabel) return;
        m_attemptLabel->setString(fmt::format("Attempt {}", m_level->m_attempts.value()).c_str());
    }

    /// Show Layout: everything you can touch turns white. Decoration is never
    /// activated, see GameObject::activateObject.
    static void simplify(GameObject* object) {
        if (object->m_isTrigger || object->m_objectType == GameObjectType::Decoration) return;
        constexpr int White = 1011;
        // 0 means the sprite has no colour of its own, like portals and orbs.
        if (object->m_activeMainColorID > 0) object->m_activeMainColorID = White;
        if (object->m_activeDetailColorID > 0) object->m_activeDetailColorID = White;
    }

    static constexpr int AboveEverything = 10000;

    /// Solid Wave Trail: in front of every object for as long as there is a trail to see.
    static bool liftWaveTrail(PlayerObject* player, std::optional<int>& original) {
        static auto& solid = feature("cosmetic.solid_wave");
        auto* trail = player->m_waveTrail;
        if (!trail) return false;
        bool const lifted = solid.active() && (player->m_isDart || trail->m_nBufferCount > 0);
        if (lifted && trail->getZOrder() != AboveEverything - 1) {
            original = trail->getZOrder();
            trail->setZOrder(AboveEverything - 1);
        } else if (!lifted && original) {
            trail->setZOrder(*original);
            original.reset();
        }
        return lifted;
    }

    void updatePlayerOrder() {
        static auto& p1Top = feature("cosmetic.p1_on_top");
        static auto& top = feature("cosmetic.player_on_top");
        if (!m_player1 || !m_player2) return;
        auto& original = m_fields->gameOrder;
        // Outside dual mode Player 2 waits in another layer.
        bool const together = m_player1->getParent() == m_player2->getParent();
        // The icon stays in front of its trail, so it goes up with it.
        bool const liftedFirst = liftWaveTrail(m_player1, m_fields->trailOrder[0]), liftedSecond = liftWaveTrail(m_player2, m_fields->trailOrder[1]);
        bool const above = top.active() || liftedFirst || liftedSecond;
        bool const wanted = above || (p1Top.active() && together);
        if (wanted && !original) original = {m_player1->getZOrder(), m_player2->getZOrder()};
        if (!original) return;
        auto [first, second] = *original;
        if (above) first = second = AboveEverything;
        if (p1Top.active() && together) first = std::max(first, second + 1);
        if (m_player1->getZOrder() != first) m_player1->setZOrder(first);
        if (m_player2->getZOrder() != second) m_player2->setZOrder(second);
        if (!wanted) original.reset();
    }

    /// Presses and lets go in turn, at most once per frame.
    void updateAutoClicker(float dt) {
        static auto& clicker = feature("level.auto_clicker");
        static auto& rate = option("level.auto_clicker", "rate");
        static auto& holding = option("level.auto_clicker", "holding");
        static std::array<Option*, 2> const players{&option("level.auto_clicker", "p1"), &option("level.auto_clicker", "p2")};
        auto& f = *m_fields.self();
        auto& session = App::get().session;
        bool const on = clicker.active() && dt > 0;
        f.clickTimer = on ? f.clickTimer + dt : 0;
        double const half = 0.5 / rate.asFloat();
        bool const due = on && f.clickTimer >= half;
        // The rest counts for the next click, but a long pause must not end in a burst.
        if (due) f.clickTimer = std::min(f.clickTimer - half, 3 * half);
        for (size_t i = 0; i < 2; ++i) {
            bool const wanted = on && players[i]->asBool() && (!holding.asBool() || session.jumpHeld[i]);
            bool const press = wanted && due && !f.clicking[i];
            if (!press && !(f.clicking[i] && (due || !wanted))) continue;
            f.clicking[i] = press;
            session.autoClicking = true;
            handleButton(press, static_cast<int>(PlayerButton::Jump), i == 0);
            session.autoClicking = false;
        }
    }

    void startPractice() {
        static auto& automatic = feature("level.auto_practice");
        if (std::exchange(m_fields->startedPractice, true)) return; // only as the level opens
        if (automatic.active() && !m_isPracticeMode) togglePracticeMode(true);
    }

    void updateGhosts() {
        static auto& force = feature("cosmetic.force_ghost");
        auto& forced = m_fields->ghostForced;
        if (!force.active() && !forced) return;
        for (auto* player : {m_player1, m_player2}) {
            if (!player) continue;
            auto const wanted = force.active() ? GhostType::Enabled : GhostType::Disabled;
            if (player->m_ghostType != wanted) player->toggleGhostEffect(wanted);
        }
        forced = force.active();
    }

    void updatePauseZoom() {
        // The level runs again, so whatever Pause Zoom did is over.
        if (getScale() == 1 && getPosition() == CCPointZero) return;
        setScale(1);
        setPosition(CCPointZero);
    }

    /// Only on the player in the level. The icons you chose are never touched.
    void randomizeIcons() {
        static auto& random = feature("cosmetic.random_icons");
        static auto& icons = option("cosmetic.random_icons", "icons");
        static auto& colors = option("cosmetic.random_icons", "colors");
        auto& changed = m_fields->randomLook;
        randomLook::active = random.active() && icons.asBool();
        if (!random.active() && !changed) return;
        randomLook::roll();
        auto* manager = GameManager::get();
        int index = 0;
        for (auto* player : {m_player1, m_player2}) {
            if (!player) continue;
            auto first = manager->colorForIdx(manager->getPlayerColor());
            auto second = manager->colorForIdx(manager->getPlayerColor2());
            if (index++) std::swap(first, second);
            if (random.active() && colors.asBool()) first = randomLook::color(), second = randomLook::color();
            if (icons.asBool() || !random.active()) randomLook::apply(player);
            player->setColor(first);
            player->setSecondColor(second);
        }
        changed = random.active();
    }

    void kill() {
        m_fields->forceKill = true;
        destroyPlayer(m_player1, nullptr);
        m_fields->forceKill = false;
    }

    void updateNoclip() {
        static auto& noclip = feature("level.noclip");
        static auto& accuracy = option("level.noclip", "min_accuracy");
        static auto& deaths = option("level.noclip", "max_deaths");
        auto& session = App::get().session;
        if (!noclip.active() || session.noclipSuspended) return;
        session.noclip.endFrame();
        // The next real hit kills, exactly as if noclip had been switched off.
        if (session.noclip.exceeds(accuracy.asFloat(), deaths.asInt())) session.noclipSuspended = true;
    }

    /// Starting past the target (StartPos, checkpoint) must not kill on every respawn.
    void armAutoKill() {
        static auto& percent = option("level.auto_kill", "percent");
        m_fields->autoKillArmed = m_isPlatformer || getCurrentPercent() < percent.asFloat();
    }

    void updateAutoKill() {
        static auto& autoKill = feature("level.auto_kill");
        static auto& percent = option("level.auto_kill", "percent");
        static auto& seconds = option("level.auto_kill", "seconds");
        if (!autoKill.active()) return;
        bool const atPercent = m_fields->autoKillArmed && !m_isPlatformer && percent.asFloat() > 0 &&
            getCurrentPercent() >= percent.asFloat();
        bool const atTime = seconds.asFloat() > 0 && App::get().session.attemptTime >= seconds.asFloat();
        if (atPercent || atTime) kill();
    }

    void updateHitboxes() {
        static auto& always = feature("level.hitboxes");
        static auto& onDeath = feature("level.hitboxes_on_death");
        bool const dead = m_player1 && m_player1->m_isDead;
        m_fields->showHitboxes = always.active() || (onDeath.active() && dead);
        bool const draw = m_fields->showHitboxes;
        if (!draw && !m_fields->drawing) return; // leave the game's own practice option alone
        m_fields->drawing = draw;
        toggleDebugDraw(); // shows or hides the drawings by the answers above
        if (m_debugDrawNode2) m_debugDrawNode2->setVisible(shouldDrawHitboxTrail()); // the game leaves the last trail there
        if (draw) updateDebugDraw();
    }

    /// Hides things every frame, since the game shows them again on its own, and
    /// restores them once when the feature is switched off.
    void updateHidden() {
        static auto& player = feature("cosmetic.hide_player");
        if (player.active() || m_fields->hidPlayers) {
            bool const show = !player.active();
            m_fields->hidPlayers = !show;
            if (m_player1) m_player1->setVisible(show);
            if (m_player2) m_player2->setVisible(show && m_gameState.m_isDualMode);
        }
        static auto& pause = feature("cosmetic.hide_pause_button");
        if ((pause.active() || m_fields->hidPauseButton) && m_uiLayer && m_uiLayer->m_pauseBtn) {
            m_fields->hidPauseButton = pause.active();
            m_uiLayer->m_pauseBtn->setVisible(!pause.active());
        }
        static auto& practice = feature("interface.hide_practice");
        if ((practice.active() || m_fields->hidPracticeButtons) && m_uiLayer && m_uiLayer->m_checkpointMenu) {
            m_fields->hidPracticeButtons = practice.active();
            m_uiLayer->m_checkpointMenu->setVisible(!practice.active() && m_isPracticeMode);
        }
    }
};

class $modify(PauseLayer) {
    /// This button enters practice mode without calling togglePracticeMode.
    void onPracticeMode(CCObject* sender) {
        if (auto* play = PlayLayer::get()) static_cast<MetroPlayLayer*>(play)->applyPracticeMusic();
        PauseLayer::onPracticeMode(sender);
    }
};

// Second line of defence: nothing below is written while safe mode is on, whichever
// path in the game asked for it.
class $modify(GJGameLevel) {
    void savePercentage(int percent, bool isPracticeMode, int clicks, int attempts, bool isChkValid) {
        if (PlayLayer::get() && App::get().blocksProgress()) return;
        GJGameLevel::savePercentage(percent, isPracticeMode, clicks, attempts, isChkValid);
    }
};

class $modify(GameManager) {
    // Hands out the achievements, and their icons, for getting through a main level.
    void reportPercentageForLevel(int levelID, int percent, bool isPlatformer) {
        if (PlayLayer::get() && App::get().blocksProgress()) return;
        GameManager::reportPercentageForLevel(levelID, percent, isPlatformer);
    }
};

class $modify(GameStatsManager) {
    void incrementStat(char const* key, int amount) {
        std::string_view const stat = key ? key : "";
        bool const jumpsOrAttempts = stat == "1" || stat == "2";
        if (jumpsOrAttempts && PlayLayer::get() && App::get().blocksProgress()) return;
        GameStatsManager::incrementStat(key, amount);
    }
};
