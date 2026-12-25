#include "App.hpp"
#include "core/FrameLock.hpp"
#include "Backrooms.hpp"
#include "ReplayBot.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/CCDrawNode.hpp>
#include <Geode/modify/CCScheduler.hpp>
#include <Geode/modify/EffectGameObject.hpp>
#include <Geode/modify/ArtTriggerGameObject.hpp>
#include <Geode/modify/CameraTriggerGameObject.hpp>
#include <Geode/modify/CountTriggerGameObject.hpp>
#include <Geode/modify/ItemTriggerGameObject.hpp>
#include <Geode/modify/RandTriggerGameObject.hpp>
#include <Geode/modify/SequenceTriggerGameObject.hpp>
#include <Geode/modify/SpawnTriggerGameObject.hpp>
#include <Geode/modify/TimerTriggerGameObject.hpp>
#include <Geode/modify/TransformTriggerGameObject.hpp>
#include <Geode/modify/TriggerControlGameObject.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/GJGameState.hpp>
#include <Geode/modify/RewardUnlockLayer.hpp>

#include <algorithm>
#include <random>

using namespace geode::prelude;
using namespace metro;

namespace {
float g_flipSeconds = -1; ///< set while a mirror portal starts its flip
float g_hitboxLine = 0;    ///< how thick the game's hitbox lines get while it draws them, 0 for as they are

/// The game draws these lines, so they are made thicker on their way in. One of these
/// functions may use another, and only the first may change anything.
struct Thicker {
    float const line = std::exchange(g_hitboxLine, 0.f);
    ~Thicker() { g_hitboxLine = line; }
    void set(float& width, BorderAlignment& alignment) const {
        if (line <= 0 || width <= 0) return;
        width = line;
        alignment = BorderAlignment::Center; // half on each side, so the edge stays where it is
    }
};
}

class $modify(CCDrawNode) {
    bool drawPolygon(CCPoint* points, unsigned int count, ccColor4F const& fill, float width, ccColor4F const& color, BorderAlignment alignment) {
        Thicker const thicker;
        thicker.set(width, alignment);
        return CCDrawNode::drawPolygon(points, count, fill, width, color, alignment);
    }
    bool drawCircle(CCPoint const& at, float radius, ccColor4F const& fill, float width, ccColor4F const& color, unsigned int parts) {
        Thicker const thicker;
        BorderAlignment unused{};
        thicker.set(width, unused);
        return CCDrawNode::drawCircle(at, radius, fill, width, color, parts);
    }
    bool drawRect(CCRect const& rect, ccColor4F const& fill, float width, ccColor4F const& color, BorderAlignment alignment) {
        Thicker const thicker;
        thicker.set(width, alignment);
        return CCDrawNode::drawRect(rect, fill, width, color, alignment);
    }
};

class $modify(GJGameState) {
    void tweenValue(float from, float to, int action, float duration, int easing, float rate, int uniqueID, int controlID) {
        constexpr int Flip = 7;
        if (g_flipSeconds > 0 && action == Flip) duration = g_flipSeconds;
        GJGameState::tweenValue(from, to, action, duration, easing, rate, uniqueID, controlID);
    }
};

class $modify(GJBaseGameLayer) {
    bool isPlaying() { return static_cast<GJBaseGameLayer*>(PlayLayer::get()) == this; }

    void update(float dt) {
        if (isPlaying() && backrooms::active()) return;
        static auto& stepper = feature("level.frame_stepper");
        if (stepper.active() && isPlaying()) {
            auto& requested = App::get().session.stepRequested;
            if (!requested) return;
            requested = false;
            dt = 1.f / 240.f;
        }
        GJBaseGameLayer::update(dt);
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        if (isPlaying()) {
            auto& app = App::get();
            auto& bot = ReplayBot::get();
            // Here rather than at the touch level, because mods like Click Between
            // Frames read the mouse themselves and call this directly.
            if (down && (app.menuOpen() || backrooms::active()) && !bot.injecting()) return;
            if (button == int(PlayerButton::Jump) && !app.session.autoClicking) app.session.jumpHeld[isPlayer1 ? 0 : 1] = down;
            if (bot.capture(down, button, isPlayer1)) return;
            if (button >= 1 && button <= 3) app.session.held[isPlayer1 ? 0 : 1][size_t(button)] = down;
            if (down && button == static_cast<int>(PlayerButton::Jump)) app.session.cps.click(now());
        }
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }

    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        if (isPlaying()) ReplayBot::get().step(PlayLayer::get());
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
    }

    void collisionCheckObjects(PlayerObject* player, std::vector<GameObject*>* objects, int count, float dt) {
        GJBaseGameLayer::collisionCheckObjects(player, objects, count, dt);
        static auto& coins = feature("level.practice_coins");
        if (!coins.active() || !m_isPracticeMode || !isPlaying()) return;
        // The game skips coins in practice mode, so show it only the coins, as if in normal mode.
        static std::vector<GameObject*> found;
        found.clear();
        for (int i = 0; i < count; ++i) {
            auto* object = (*objects)[i];
            if (object->m_objectType == GameObjectType::SecretCoin || object->m_objectType == GameObjectType::UserCoin) {
                found.push_back(object);
            }
        }
        if (found.empty()) return;
        m_isPracticeMode = false;
        GJBaseGameLayer::collisionCheckObjects(player, &found, static_cast<int>(found.size()), dt);
        m_isPracticeMode = true;
    }

    void loadLevelSettings() {
        static auto& platformer = feature("level.force_platformer");
        // PlayLayer has its own copy of the settings, so the level itself stays as it is.
        if (platformer.active() && m_levelSettings && typeinfo_cast<PlayLayer*>(this)) m_levelSettings->m_platformerMode = true;
        GJBaseGameLayer::loadLevelSettings();
    }

    void updateDebugDraw() {
        static auto& always = feature("level.hitboxes");
        static auto& onDeath = feature("level.hitboxes_on_death");
        static auto& colors = feature("level.hitbox_colors");
        bool const wanted = always.active() || (onDeath.active() && m_player1 && m_player1->m_isDead);
        bool const ours = wanted && isPlaying() && m_debugDrawNode && m_debugDrawNode->m_pBuffer;
        g_hitboxLine = ours ? hitboxLine() : 0;
        GJBaseGameLayer::updateDebugDraw();
        g_hitboxLine = 0;
        if (ours) {
            removePlayers(m_debugDrawNode);
            // Not mixed with the level behind them, which would wash them out.
            for (auto* node : {m_debugDrawNode, m_debugDrawNode2}) {
                if (node) node->setBlendFunc({GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA});
            }
        }
        if (ours || colors.active()) {
            recolor(m_debugDrawNode);
            recolor(m_debugDrawNode2);
        }
        if (ours) drawPlayers();
    }

    /// The same thickness on the screen however far the camera is.
    float hitboxLine() {
        static auto& always = feature("level.hitboxes");
        static auto& whilePlaying = option("level.hitboxes", "width");
        static auto& afterDeath = option("level.hitboxes_on_death", "width");
        auto const& width = always.active() ? whilePlaying : afterDeath;
        float const zoom = m_objectLayer ? std::abs(m_objectLayer->getScale()) : 1.f;
        return width.asFloat() / (zoom > 0 ? zoom : 1.f);
    }

    static Color hitboxColor(Option const& chosen) {
        static auto& own = feature("level.hitbox_colors");
        return std::get<Color>(own.active() ? chosen.value : chosen.fallback);
    }

    /// The game draws one box that turns with the icon, which is not what it checks. These are:
    /// the square for spikes and most objects, the circle for saws and slopes, and the small
    /// square in the middle, which must not touch a block.
    void drawPlayers() {
        auto pick = [](Option const& chosen) {
            auto const c = hitboxColor(chosen);
            return ccColor4F{c.r, c.g, c.b, c.a};
        };
        static auto& player = option("level.hitbox_colors", "player");
        static auto& solid = option("level.hitbox_colors", "solid");
        auto const outer = pick(player), inner = pick(solid);
        ccColor4F const empty{0, 0, 0, 0};
        float const line = hitboxLine();
        auto* node = m_debugDrawNode;
        for (auto* p : {m_player1, m_gameState.m_isDualMode ? m_player2 : nullptr}) {
            if (!p) continue;
            auto const box = p->getObjectRect(), core = p->getObjectRect(InnerHitbox, InnerHitbox);
            node->drawRect(box, empty, line, outer, BorderAlignment::Center);
            node->drawCircle({box.getMidX(), box.getMidY()}, box.size.width / 2, empty, line, outer, 32);
            node->drawRect(core, empty, line, inner, BorderAlignment::Center);
        }
    }

    /// Takes the game's own player box out of the drawing. It is the only thing in yellow.
    static void removePlayers(CCDrawNode* node) {
        int kept = 0;
        for (int i = 0; i + 2 < node->m_nBufferCount; i += 3) {
            auto const& c = node->m_pBuffer[i].colors;
            if (c.r == 255 && c.g == 255 && c.b == 0) continue;
            for (int k = 0; k < 3; ++k) node->m_pBuffer[kept++] = node->m_pBuffer[i + k];
        }
        node->m_nBufferCount = kept;
        node->m_bDirty = true;
    }

    /// The game draws solids blue, hazards red, the player yellow and the rest green.
    static void recolor(CCDrawNode* node) {
        if (!node || !node->m_pBuffer) return;
        static auto& solids = option("level.hitbox_colors", "solid");
        static auto& hazards = option("level.hitbox_colors", "hazard");
        static auto& players = option("level.hitbox_colors", "player");
        static auto& others = option("level.hitbox_colors", "other");
        auto const solid = hitboxColor(solids), hazard = hitboxColor(hazards), player = hitboxColor(players), other = hitboxColor(others);
        for (int i = 0; i < node->m_nBufferCount; ++i) {
            auto& c = node->m_pBuffer[i].colors;
            auto const& to = (c.b > c.r && c.b > c.g ? solid : c.r > 127 && c.g > 127 ? player : c.r > c.g ? hazard : other);
            auto part = [](float v) { return static_cast<GLubyte>(v * 255 + 0.5f); };
            c = {part(to.r), part(to.g), part(to.b), static_cast<GLubyte>(c.a * to.a)}; // fills stay see-through
        }
        node->m_bDirty = true;
    }

    void shakeCamera(float duration, float strength, float interval) {
        static auto& off = feature("cosmetic.no_shake");
        if (!off.active()) GJBaseGameLayer::shakeCamera(duration, strength, interval);
    }

    void updateZoom(float zoom, float duration, int easing, float rate, int uniqueID, int controlID) {
        static auto& off = feature("cosmetic.no_zoom");
        static auto& offInEditor = feature("creator.no_playtest_zoom");
        if (off.active() && isPlaying()) return;
        if (offInEditor.active() && static_cast<GJBaseGameLayer*>(LevelEditorLayer::get()) == this) return;
        GJBaseGameLayer::updateZoom(zoom, duration, easing, rate, uniqueID, controlID);
    }

    void toggleFlipped(bool flip, bool noEffects) {
        static auto& off = feature("cosmetic.no_mirror");
        // Un-flipping always goes through, so switching this on mid-level cannot leave the screen mirrored.
        if (flip && off.active()) return;
        static auto& custom = feature("level.mirror_speed");
        static auto& seconds = option("level.mirror_speed", "seconds");
        if (custom.active() && isPlaying()) {
            g_flipSeconds = seconds.asFloat();
            if (g_flipSeconds <= 0) noEffects = true; // the game's way of flipping at once
        }
        GJBaseGameLayer::toggleFlipped(flip, noEffects);
        g_flipSeconds = -1;
    }

    void lightningFlash(CCPoint from, CCPoint to, ccColor3B color, float lineWidth, float duration, int displacement,
                        bool flash, float opacity) {
        static auto& off = feature("cosmetic.no_lightning");
        if (off.active()) return;
        GJBaseGameLayer::lightningFlash(from, to, color, lineWidth, duration, displacement, flash, opacity);
    }
};

namespace {

bool changesColor(int id) {
    // Colour triggers old and new, then Pulse and Alpha.
    static constexpr int ids[] = {29, 30, 104, 105, 221, 717, 718, 743, 744, 899, 900, 915, 1006, 1007};
    return std::ranges::find(ids, id) != std::end(ids);
}

bool movesCamera(int id) {
    return id == 1914 || id == 1916 || id == 2015 || id == 2062; // Static, Offset, Rotate, Edge
}

/// Whether one of our hacks wants this trigger to do nothing.
bool skipsTrigger(EffectGameObject* trigger) {
    auto* play = PlayLayer::get();
    if (!play) return false;
    static auto& stop = feature("cosmetic.stop_triggers");
    static auto& noCamera = feature("cosmetic.no_camera");
    static auto& layout = feature("level.layout");
    int const id = trigger->m_objectID;
    return (stop.active() && play->m_player1 && play->m_player1->m_isDead) ||
        (noCamera.active() && movesCamera(id)) || (layout.active() && changesColor(id));
}

} // namespace

// Each of these kinds has its own way of running, so each needs its own hook.
#define METRO_TRIGGER(Kind)                                                                              \
    class $modify(Kind) {                                                                                \
        void triggerObject(GJBaseGameLayer* layer, int uniqueID, std::vector<int> const* remapKeys) {    \
            if (!skipsTrigger(this)) Kind::triggerObject(layer, uniqueID, remapKeys);                    \
        }                                                                                                \
    }
METRO_TRIGGER(EffectGameObject);
METRO_TRIGGER(ArtTriggerGameObject);
METRO_TRIGGER(CameraTriggerGameObject);
METRO_TRIGGER(CountTriggerGameObject);
METRO_TRIGGER(ItemTriggerGameObject);
METRO_TRIGGER(RandTriggerGameObject);
METRO_TRIGGER(SequenceTriggerGameObject);
METRO_TRIGGER(SpawnTriggerGameObject);
METRO_TRIGGER(TimerTriggerGameObject);
METRO_TRIGGER(TransformTriggerGameObject);
METRO_TRIGGER(TriggerControlGameObject);
#undef METRO_TRIGGER

namespace {
WeakRef<RewardUnlockLayer> g_chest;
}

class $modify(GJBaseGameLayer) {
    void pickupItem(EffectGameObject* item) {
        GJBaseGameLayer::pickupItem(item);
        static auto& shower = feature("cosmetic.coin_shower");
        static auto& amount = option("cosmetic.coin_shower", "amount");
        bool const coin = item->m_objectType == GameObjectType::SecretCoin || item->m_objectType == GameObjectType::UserCoin;
        if (!shower.active() || !coin || !PlayLayer::get()) return;
        for (int i = 0; i < amount.asInt(); ++i) {
            auto* extra = CCSprite::createWithSpriteFrameName(item->m_objectType == GameObjectType::SecretCoin
                                                                  ? "secretCoin_01_001.png" : "secretCoin_2_01_001.png");
            if (!extra) return;
            // Not the game's own random numbers: levels use those.
            static std::minstd_rand random{std::random_device{}()};
            auto between = [](float low, float high) { return std::uniform_real_distribution<float>(low, high)(random); };
            float const seconds = between(0.7f, 1.2f);
            extra->setPosition(item->getPosition());
            extra->setScale(between(0.3f, 0.6f));
            extra->runAction(CCRotateBy::create(seconds, between(-360, 360)));
            extra->runAction(CCSequence::create(
                CCJumpBy::create(seconds, {between(-90, 150), -120}, between(60, 150), 1),
                CCRemoveSelf::create(), nullptr));
            m_objectLayer->addChild(extra, 1000);
        }
    }
};

class $modify(RewardUnlockLayer) {
    bool init(int type, RewardsPage* page) {
        if (!RewardUnlockLayer::init(type, page)) return false;
        g_chest = WeakRef<RewardUnlockLayer>(this);
        return true;
    }
};

class $modify(CCScheduler) {
    static float chestSpeed() {
        static auto& fast = feature("universal.fast_chests");
        static auto& speed = option("universal.fast_chests", "speed");
        if (!fast.active()) return 1;
        auto chest = g_chest.lock();
        return chest && chest->isRunning() ? speed.asFloat() : 1;
    }

    void update(float dt) {
        static auto& speedhack = feature("speedhack.speed");
        static auto& speed = option("speedhack.speed", "speed");
        static auto& audio = option("speedhack.speed", "audio");
        float const factor = speedhack.active() ? speed.asFloat() : 1.f;

        // Only touch the pitch when our value changes, so other mods can use it too.
        static float appliedPitch = 1.f;
        float const pitch = speedhack.active() && audio.asBool() ? factor : 1.f;
        if (pitch != appliedPitch) {
            FMOD::ChannelGroup* master = nullptr;
            auto* engine = FMODAudioEngine::get();
            if (engine && engine->m_system && engine->m_system->getMasterChannelGroup(&master) == FMOD_OK && master) {
                master->setPitch(pitch);
                appliedPitch = pitch;
            }
        }
        static auto& lock = feature("display.lock_delta");
        static auto& slowest = option("display.lock_delta", "slowest");
        static auto& realTime = option("display.lock_delta", "real_time");
        static FrameLock frameLock;
        if (lock.active()) dt = frameLock.next(dt, 1.f / float(slowest.asInt()), realTime.asBool());
        CCScheduler::update(dt * factor * chestSpeed());
    }
};
