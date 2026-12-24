// Hacks that change how the player moves or what it touches.

#include "App.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/modify/UILayer.hpp>

#include <algorithm>
#include <cmath>
#include <optional>

using namespace geode::prelude;
using namespace metro;

namespace {

std::optional<double> g_step;              ///< set while Physics TPS runs a single step
PlayerObject* g_keepsGravity = nullptr;    ///< Shipcopter decides this player's gravity

bool isHazard(GameObject* object) {
    return object->m_objectType == GameObjectType::Hazard || object->m_objectType == GameObjectType::AnimatedHazard;
}

bool isBlock(GameObject* object) {
    return object->m_objectType == GameObjectType::Solid || object->m_objectType == GameObjectType::Slope ||
        object->m_objectType == GameObjectType::Breakable;
}

bool isPortal(GameObject* object) {
    switch (object->m_objectType) {
        case GameObjectType::InverseGravityPortal: case GameObjectType::NormalGravityPortal:
        case GameObjectType::GravityTogglePortal: case GameObjectType::ShipPortal: case GameObjectType::CubePortal:
        case GameObjectType::BallPortal: case GameObjectType::UfoPortal: case GameObjectType::WavePortal:
        case GameObjectType::RobotPortal: case GameObjectType::SpiderPortal: case GameObjectType::SwingPortal:
        case GameObjectType::InverseMirrorPortal: case GameObjectType::NormalMirrorPortal:
        case GameObjectType::RegularSizePortal: case GameObjectType::MiniSizePortal:
        case GameObjectType::DualPortal: case GameObjectType::SoloPortal: case GameObjectType::TeleportPortal: return true;
        default: return false;
    }
}

bool isOrbOrPad(GameObject* object) {
    switch (object->m_objectType) {
        case GameObjectType::YellowJumpPad: case GameObjectType::PinkJumpPad: case GameObjectType::RedJumpPad:
        case GameObjectType::GravityPad: case GameObjectType::SpiderPad:
        case GameObjectType::YellowJumpRing: case GameObjectType::PinkJumpRing: case GameObjectType::RedJumpRing:
        case GameObjectType::GravityRing: case GameObjectType::GreenRing: case GameObjectType::DropRing:
        case GameObjectType::CustomRing: case GameObjectType::DashRing: case GameObjectType::GravityDashRing:
        case GameObjectType::SpiderOrb: case GameObjectType::TeleportOrb: return true;
        default: return false;
    }
}

} // namespace

int metro::physicsRate() {
    static auto& tps = feature("display.tps");
    static auto& rate = option("display.tps", "rate");
    static auto& stepper = feature("level.frame_stepper");
    return tps.active() && !stepper.active() ? rate.asInt() : 240;
}

class $modify(PhysicsLayer, GJBaseGameLayer) {
    struct Fields {
        double rest = 0; ///< time that did not fill a whole step yet
        bool scanned = false;
        std::vector<GameObject*> coins;
    };

    bool isPlaying() { return static_cast<GJBaseGameLayer*>(PlayLayer::get()) == this; }

    void update(float dt) {
        int const rate = physicsRate();
        auto& session = App::get().session;
        if (!isPlaying()) return GJBaseGameLayer::update(dt);
        if (rate == 240 || m_resumeTimer > 0) {
            GJBaseGameLayer::update(dt);
            session.leftover = std::clamp(m_extraDelta, -1. / 240, 1. / 240);
            return;
        }
        // The game always takes at least one step per update, so shorter updates mean more steps.
        double const step = std::min(m_gameState.m_timeWarp, 1.f) / double(rate);
        auto& rest = m_fields->rest;
        rest += dt; // all of it, even after a hitch: the music does not wait either
        int const steps = static_cast<int>(rest / step);
        rest -= steps * step;
        for (int i = 0; i < std::max(steps, 1); ++i) {
            g_step = steps ? step : 0;
            GJBaseGameLayer::update(static_cast<float>(*g_step));
            g_step.reset();
        }
        session.leftover = std::min(rest, step);
    }

    double getModifiedDelta(float dt) {
        double const simulated = g_step ? *g_step : GJBaseGameLayer::getModifiedDelta(dt);
        if (isPlaying()) App::get().session.simulated += simulated;
        return simulated;
    }

    void collisionCheckObjects(PlayerObject* player, std::vector<GameObject*>* objects, int count, float dt) {
        static auto& off = feature("level.no_collision");
        static auto& hazards = option("level.no_collision", "hazards");
        static auto& blocks = option("level.no_collision", "blocks");
        static auto& orbs = option("level.no_collision", "orbs");
        static auto& portals = option("level.no_collision", "portals");
        static auto& allModes = feature("level.all_modes");
        bool const portalsToo = allModes.active() && m_isPlatformer && isPlaying();
        if (!off.active()) {
            GJBaseGameLayer::collisionCheckObjects(player, objects, count, dt);
            if (portalsToo) usePlatformerPortals(player, *objects, count, dt);
            return;
        }
        static std::vector<GameObject*> kept;
        kept.clear();
        for (int i = 0; i < count; ++i) {
            auto* object = (*objects)[i];
            bool const skip = (hazards.asBool() && isHazard(object)) || (blocks.asBool() && isBlock(object)) ||
                (orbs.asBool() && isOrbOrPad(object)) || (portals.asBool() && isPortal(object));
            if (!skip) kept.push_back(object);
        }
        GJBaseGameLayer::collisionCheckObjects(player, &kept, static_cast<int>(kept.size()), dt);
        if (portalsToo) usePlatformerPortals(player, kept, static_cast<int>(kept.size()), dt);
    }

    /// The game skips wave and swing portals in platformer levels, and nothing else because of them.
    void usePlatformerPortals(PlayerObject* player, std::vector<GameObject*> const& objects, int count, float dt) {
        static std::vector<GameObject*> found;
        found.clear();
        for (int i = 0; i < count; ++i) {
            auto const type = objects[i]->m_objectType;
            if (type == GameObjectType::WavePortal || type == GameObjectType::SwingPortal) found.push_back(objects[i]);
        }
        if (found.empty()) return;
        m_isPlatformer = false;
        GJBaseGameLayer::collisionCheckObjects(player, &found, static_cast<int>(found.size()), dt);
        m_isPlatformer = true;
    }

    void setupLevelStart(LevelSettingsObject* settings) {
        int const mode = settings->m_startMode;
        GJBaseGameLayer::setupLevelStart(settings);
        static auto& allModes = feature("level.all_modes");
        if (!allModes.active() || !m_isPlatformer || !isPlaying()) return;
        // The game starts these as a cube, and forgets what the level asked for.
        constexpr int Wave = 4, Swing = 7;
        if (mode != Wave && mode != Swing) return;
        settings->m_startMode = mode;
        for (auto* player : {m_player1, m_player2}) {
            if (mode == Wave) player->toggleDartMode(true, true);
            else player->toggleSwingMode(true, true);
        }
    }

    int checkCollisions(PlayerObject* player, float dt, bool ignoreDamage) {
        int const result = GJBaseGameLayer::checkCollisions(player, dt, ignoreDamage);
        static auto& pickup = feature("level.auto_coins");
        if (pickup.active() && isPlaying() && player == m_player1 && !player->m_isDead) pickUpCoins(dt);
        return result;
    }

    /// Brings each coin you have passed to you for one check, so the game picks it up by its own rules.
    void pickUpCoins(float dt) {
        auto& f = *m_fields.self();
        if (!f.scanned) {
            f.scanned = true;
            for (auto* object : CCArrayExt<GameObject*>(m_objects)) {
                if (object->m_objectType == GameObjectType::SecretCoin || object->m_objectType == GameObjectType::UserCoin) {
                    f.coins.push_back(object);
                }
            }
        }
        static std::vector<GameObject*> one(1);
        for (auto* coin : f.coins) {
            if (coin->m_isGroupDisabled || coin->m_isDisabled) continue;
            if (!m_isPlatformer && coin->getPositionX() > m_player1->getPositionX()) continue;
            coin->m_objectRect = m_player1->getObjectRect();
            coin->m_isObjectRectDirty = false;
            one[0] = coin;
            collisionCheckObjects(m_player1, &one, 1, dt);
            coin->m_isObjectRectDirty = true;
        }
    }
};

class $modify(PlayLayer) {
    void addObject(GameObject* object) {
        PlayLayer::addObject(object);
        static auto& multiplier = feature("level.hitbox_size");
        static auto& hazard = option("level.hitbox_size", "hazard");
        static auto& block = option("level.hitbox_size", "block");
        if (!multiplier.active() || !object || object == m_anticheatSpike) return;
        bool const solid = object->m_objectType == GameObjectType::Solid;
        if (!solid && !isHazard(object)) return; // a bigger slope would no longer line up
        float const by = (solid ? block : hazard).asFloat();
        object->m_spriteWidthScale *= by;
        object->m_spriteHeightScale *= by;
        object->m_objectRadius *= by; // saws are circles
        object->m_isObjectRectDirty = true;
        object->m_isOrientedBoxDirty = true;
    }
};

class $modify(PlayerObject) {
    struct Fields {
        bool forcedIce = false;
    };

    static bool allIce() {
        static auto& ice = feature("level.force_ice");
        return ice.active();
    }

    // The game takes "on ice" from the block you stand on, and keeps it where there is no block.
    void postCollision(float dt, bool betweenSteps) {
        auto& forced = m_fields->forcedIce;
        if (forced && !allIce()) m_isOnIce = false;
        forced = allIce();
        PlayerObject::postCollision(dt, betweenSteps);
        if (forced) m_isOnIce = true;
    }

    void updateJump(float dt) {
        static auto& shipcopter = feature("level.shipcopter");
        if (auto* slope = m_currentSlope; slope && allIce() && !slope->m_isIceBlock) {
            slope->m_isIceBlock = true; // you slide down icy slopes
            updateJump(dt);
            slope->m_isIceBlock = false;
            return;
        }
        if (!shipcopter.active() || !m_isSwing || m_isDashing) return PlayerObject::updateJump(dt);
        g_keepsGravity = this; // a click must not flip it
        PlayerObject::updateJump(dt);
        g_keepsGravity = nullptr;
        bool const up = m_holdingButtons[static_cast<int>(PlayerButton::Jump)];
        if (m_isUpsideDown != up) flipGravity(up, true);
    }

    void flipGravity(bool flip, bool noEffects) {
        if (g_keepsGravity != this) PlayerObject::flipGravity(flip, noEffects);
    }
};

class $modify(UILayer) {
    void keyDown(enumKeyCodes key, double timestamp) {
        static auto& ending = feature("level.pause_complete");
        auto* play = PlayLayer::get();
        if (key == KEY_Escape && ending.active() && play && !play->m_isPaused &&
            (play->m_levelEndAnimationStarted || play->m_hasCompletedLevel)) {
            return play->pauseGame(false); // the game ignores the key here
        }
        UILayer::keyDown(key, timestamp);
    }

    void onPause(CCObject* sender) {
        static auto& buffering = feature("level.pause_buffering");
        // The game refuses after a few quick pauses in a row.
        if (auto* play = PlayLayer::get(); play && buffering.active()) play->m_gameState.m_pauseCounter = 0;
        UILayer::onPause(sender);
    }
};
