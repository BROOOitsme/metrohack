#include "App.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/EffectGameObject.hpp>
#include <Geode/modify/EnhancedGameObject.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/GameObject.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/modify/RingObject.hpp>

#include <algorithm>
#include <cmath>
#include <unordered_set>

using namespace geode::prelude;
using namespace metro;

// Show Trajectory runs a hidden copy of the player ahead of time through the game's
// own physics. While `g_sim` is set, everything that would change the level, play an
// effect or tell another mod that something happened is stopped by the hooks below.
// They run before every other mod's, so none of them sees the copy die.

namespace {

struct Simulation {
    PlayerObject* ghost;
    PlayerObject* real;
    bool ended = false;                  ///< died, or reached something we cannot follow
    std::unordered_set<GameObject*> used; ///< portals, pads and orbs work once
    bool moved = false;                  ///< a mode portal gave the copy its own floor and ceiling
    float floor = 0, ceiling = 0;
};
Simulation* g_sim = nullptr;

template <class Self>
void runFirst(Self& self, std::initializer_list<char const*> hooks) {
    for (auto* name : hooks) {
        if (auto hook = self.getHook(name)) hook.unwrap()->setPriority(Priority::First);
        else log::warn("Show Trajectory: no hook {}", name);
    }
}

ccColor4F toGL(Color const& c) { return {c.r, c.g, c.b, c.a}; }

} // namespace

class $modify(TrajectoryLayer, PlayLayer) {
    static void onModify(auto& self) { runFirst(self, {"PlayLayer::destroyPlayer"}); }

    struct Fields {
        CCDrawNode* lines = nullptr;
        CCLayer* hidden = nullptr; ///< holds the copies and whatever effects they add
        PlayerObject* ghosts[2] = {};
        int ownChildren = 0;
        double drawnAt = 0;
    };

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        if (g_sim) {
            // The spike the game tests itself with at the start hurts nobody.
            if (!object || object != m_anticheatSpike) g_sim->ended = true;
            return;
        }
        PlayLayer::destroyPlayer(player, object);
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        static auto& trajectory = feature("level.trajectory");
        auto& f = *m_fields.self();
        bool const show = trajectory.active() && m_player1 && !m_player1->m_isDead && !m_hasCompletedLevel;
        if (!show) {
            if (f.lines) f.lines->clear();
            return;
        }
        // A line through the level does not go stale in 1/60 s, so high frame rates cost nothing extra.
        if (now() - f.drawnAt < 1.0 / 60) return;
        f.drawnAt = now();
        if (!prepare(f)) return;

        f.lines->clear();
        predict(f, m_player1);
        if (m_gameState.m_isDualMode && m_player2) predict(f, m_player2);
    }

    bool prepare(Fields& f) {
        if (f.hidden) return true;
        if (!m_objectLayer) return false;
        f.hidden = CCLayer::create();
        f.hidden->setVisible(false);
        m_objectLayer->addChild(f.hidden);
        for (auto*& ghost : f.ghosts) {
            ghost = PlayerObject::create(1, 1, this, f.hidden, true);
            f.hidden->addChild(ghost);
        }
        f.ownChildren = f.hidden->getChildrenCount();
        f.lines = CCDrawNode::create();
        f.lines->setBlendFunc({GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA});
        m_objectLayer->addChild(f.lines, 10000);
        return true;
    }

    void predict(Fields& f, PlayerObject* real) {
        static auto& holdColor = option("level.trajectory", "hold");
        static auto& releaseColor = option("level.trajectory", "release");
        auto* state = PlayerCheckpoint::create();
        real->saveToCheckpoint(state);
        run(f, real, state, f.ghosts[0], false, toGL(releaseColor.asColor()));
        run(f, real, state, f.ghosts[1], true, toGL(holdColor.asColor()));
        // Rings and flashes the copies made for themselves.
        while (static_cast<int>(f.hidden->getChildrenCount()) > f.ownChildren) {
            static_cast<CCNode*>(f.hidden->getChildren()->lastObject())->removeFromParentAndCleanup(true);
        }
    }

    void run(Fields& f, PlayerObject* real, PlayerCheckpoint* state, PlayerObject* ghost, bool hold, ccColor4F color) {
        static auto& seconds = option("level.trajectory", "seconds");
        static auto& width = option("level.trajectory", "width");
        static auto& box = option("level.trajectory", "hitbox");
        constexpr auto Jump = PlayerButton::Jump;

        Simulation sim{ghost, real};
        g_sim = &sim;

        // Loading a state only changes what it mentions, so traces of the last run would stay.
        ghost->resetObject();
        ghost->m_isSecondPlayer = real->m_isSecondPlayer;
        ghost->m_isPlatformer = real->m_isPlatformer;
        ghost->m_fixRobotJump = real->m_fixRobotJump;
        ghost->m_enable22Changes = real->m_enable22Changes;
        ghost->m_enableImpulseFix = real->m_enableImpulseFix;
        ghost->loadFromCheckpoint(state);
        // A speed portal touched in the last step only takes effect at the start of the next one.
        if (m_gameState.m_timeModRelated != 0) ghost->updateTimeMod(m_gameState.m_timeModRelated, true);
        ghost->m_isDead = false;
        ghost->m_playEffects = false;
        ghost->m_holdingButtons = real->m_holdingButtons;
        // The game expects a fresh press after loading, but this button is still down.
        ghost->m_jumpBuffered = real->m_jumpBuffered;
        ghost->m_wasJumpBuffered = real->m_wasJumpBuffered;
        ghost->m_stateJumpBuffered = real->m_stateJumpBuffered;
        ghost->m_statePreJump = real->m_statePreJump;
        ghost->m_wasRobotJump = real->m_wasRobotJump;
        ghost->m_stateRingJump = real->m_stateRingJump;
        ghost->m_touchedRing = real->m_touchedRing;
        ghost->m_touchedCustomRing = real->m_touchedCustomRing;
        ghost->m_ringJumpedSincePress = real->m_ringJumpedSincePress;
        ghost->m_usedRings = real->m_usedRings;
        ghost->m_lastJumpTime = real->m_lastJumpTime;
        bool const freeMode = m_gameState.m_isFreeMode; // a portal can change it, put back below

        // Holding already, or already let go: carry on, a second press would be a new jump.
        bool const holding = real->m_holdingButtons[static_cast<int>(Jump)];
        if (hold && !holding) ghost->pushButton(Jump);
        if (!hold && holding) ghost->releaseButton(Jump);

        float const warp = std::min(m_gameState.m_timeWarp, 1.f);
        int const rate = physicsRate();
        float const step = 60.f / rate * warp; // the game counts in 1/60 s
        int const steps = static_cast<int>(seconds.asFloat() * rate);
        CCPoint last = ghost->getPosition();
        for (int i = 0; i < steps && !sim.ended; ++i) {
            ghost->resetCollisionLog(false);
            ghost->updateInternalActions(1.f / rate);
            ghost->update(step);
            checkCollisions(ghost, step, false);
            ghost->updateRotation(step);
            // Every second step is smooth enough, and half the triangles.
            if (i % 2 == 0 && !sim.ended) continue;
            CCPoint const at = ghost->getPosition();
            f.lines->drawSegment(last, at, width.asFloat() / 2, color);
            last = at;
        }
        m_gameState.m_isFreeMode = freeMode;
        if (sim.ended && box.asBool()) {
            // Hazards hit the whole box, blocks only the small one in the middle.
            for (float size : {1.f, InnerHitbox}) {
                auto const rect = ghost->getObjectRect(size, size);
                CCPoint corners[] = {{rect.getMinX(), rect.getMinY()}, {rect.getMaxX(), rect.getMinY()},
                                     {rect.getMaxX(), rect.getMaxY()}, {rect.getMinX(), rect.getMaxY()}};
                f.lines->drawPolygon(corners, 4, {0, 0, 0, 0}, width.asFloat() / 2, color);
            }
        }
        g_sim = nullptr;
    }
};

class $modify(GJBaseGameLayer) {
    static void onModify(auto& self) {
        runFirst(self, {"GJBaseGameLayer::canBeActivatedByPlayer", "GJBaseGameLayer::playerTouchedTrigger",
                        "GJBaseGameLayer::destroyObject", "GJBaseGameLayer::logPickupItem",
                        "GJBaseGameLayer::gameEventTriggered", "GJBaseGameLayer::playerWillSwitchMode",
                        "GJBaseGameLayer::toggleDualMode", "GJBaseGameLayer::toggleFlipped",
                        "GJBaseGameLayer::teleportPlayer", "GJBaseGameLayer::flipGravity",
                        "GJBaseGameLayer::collisionCheckObjects", "GJBaseGameLayer::getMinPortalY",
                        "GJBaseGameLayer::getMaxPortalY"});
    }

    bool canBeActivatedByPlayer(PlayerObject* player, EffectGameObject* object) {
        if (!g_sim) return GJBaseGameLayer::canBeActivatedByPlayer(player, object);
        if (object->hasBeenActivatedByPlayer(g_sim->real)) return false;
        return g_sim->used.insert(object).second;
    }

    void playerTouchedTrigger(PlayerObject* player, EffectGameObject* object) {
        if (!g_sim) return GJBaseGameLayer::playerTouchedTrigger(player, object);
        // Of everything that can happen here, only speed changes where you go next.
        float speed = 0;
        switch (object->m_objectID) {
            case 200: speed = 0.7f; break;
            case 201: speed = 0.9f; break;
            case 202: speed = 1.1f; break;
            case 203: speed = 1.3f; break;
            case 1334: speed = 1.6f; break;
            default: return;
        }
        if (canBeActivatedByPlayer(player, object)) player->updateTimeMod(speed, true);
    }

    void collisionCheckObjects(PlayerObject* player, std::vector<GameObject*>* objects, int count, float dt) {
        if (!g_sim) return GJBaseGameLayer::collisionCheckObjects(player, objects, count, dt);
        // Coins and other pickups would be collected for real.
        static std::vector<GameObject*> kept;
        kept.clear();
        for (int i = 0; i < count; ++i) {
            auto* object = (*objects)[i];
            switch (object->m_objectType) {
                case GameObjectType::SecretCoin:
                case GameObjectType::UserCoin:
                case GameObjectType::Collectible:
                case GameObjectType::CollisionObject:
                case GameObjectType::EnterEffectObject: break;
                default: kept.push_back(object);
            }
        }
        GJBaseGameLayer::collisionCheckObjects(player, &kept, static_cast<int>(kept.size()), dt);
    }

    void flipGravity(PlayerObject* player, bool flip, bool noEffects) {
        if (g_sim) return player->flipGravity(flip, true);
        GJBaseGameLayer::flipGravity(player, flip, noEffects);
    }

    // Where a teleport leads depends on the level's state, so the line stops there.
    void teleportPlayer(TeleportPortalObject* object, PlayerObject* player) {
        if (g_sim) g_sim->ended = true;
        else GJBaseGameLayer::teleportPlayer(object, player);
    }

    void destroyObject(GameObject* object) { if (!g_sim) GJBaseGameLayer::destroyObject(object); }
    void logPickupItem(EffectGameObject* item) { if (!g_sim) GJBaseGameLayer::logPickupItem(item); }
    void gameEventTriggered(GJGameEvent event, int material, int playerID) {
        if (!g_sim) GJBaseGameLayer::gameEventTriggered(event, material, playerID);
    }
    void playerWillSwitchMode(PlayerObject* player, GameObject* object) {
        if (!g_sim) return GJBaseGameLayer::playerWillSwitchMode(player, object);
        // The game moves the ground here. The copy only needs to know where it ends up.
        if (!object) return;
        bool snap = true;
        if (object->m_classType == GameObjectClassType::Effect) {
            auto* portal = static_cast<EffectGameObject*>(object);
            m_gameState.m_isFreeMode = portal->m_cameraIsFreeMode;
            snap = !portal->m_cameraDisableGridSnap;
        }
        float const height = getGroundHeightForMode(static_cast<int>(object->getType()));
        float floor = object->getRealPosition().y - height / 2;
        if (snap) floor = std::floor(floor / 30) * 30;
        g_sim->floor = std::max(floor, 90.f);
        g_sim->ceiling = g_sim->floor + height;
        g_sim->moved = true;
    }
    float getMinPortalY() { return g_sim && g_sim->moved ? g_sim->floor : GJBaseGameLayer::getMinPortalY(); }
    float getMaxPortalY() { return g_sim && g_sim->moved ? g_sim->ceiling : GJBaseGameLayer::getMaxPortalY(); }
    void toggleDualMode(GameObject* object, bool dual, PlayerObject* player, bool noEffects) {
        if (!g_sim) GJBaseGameLayer::toggleDualMode(object, dual, player, noEffects);
    }
    void toggleFlipped(bool flip, bool noEffects) {
        if (!g_sim) GJBaseGameLayer::toggleFlipped(flip, noEffects);
    }
};

class $modify(PlayerObject) {
    static void onModify(auto& self) {
        runFirst(self, {"PlayerObject::incrementJumps", "PlayerObject::playBumpEffect",
                        "PlayerObject::playSpiderDashEffect", "PlayerObject::activateStreak"});
    }
    void incrementJumps() { if (!g_sim) PlayerObject::incrementJumps(); }
    void playBumpEffect(int type, GameObject* object) { if (!g_sim) PlayerObject::playBumpEffect(type, object); }
    void playSpiderDashEffect(CCPoint from, CCPoint to) { if (!g_sim) PlayerObject::playSpiderDashEffect(from, to); }
    void activateStreak() { if (!g_sim) PlayerObject::activateStreak(); }
};

class $modify(GameObject) {
    static void onModify(auto& self) { runFirst(self, {"GameObject::playShineEffect"}); }
    void playShineEffect() { if (!g_sim) GameObject::playShineEffect(); }
};

class $modify(EnhancedGameObject) {
    static void onModify(auto& self) {
        runFirst(self, {"EnhancedGameObject::activatedByPlayer", "EnhancedGameObject::triggerActivated"});
    }
    void activatedByPlayer(PlayerObject* player) {
        if (g_sim) g_sim->used.insert(this);
        else EnhancedGameObject::activatedByPlayer(player);
    }
    void triggerActivated(float x) { if (!g_sim) EnhancedGameObject::triggerActivated(x); }
    bool hasBeenActivatedByPlayer(PlayerObject* player) {
        if (!g_sim) return EnhancedGameObject::hasBeenActivatedByPlayer(player);
        return EnhancedGameObject::hasBeenActivatedByPlayer(g_sim->real) || (player == g_sim->ghost && g_sim->used.contains(this));
    }
};

class $modify(EffectGameObject) {
    static void onModify(auto& self) {
        runFirst(self, {"EffectGameObject::triggerObject", "EffectGameObject::playTriggerEffect"});
    }
    void triggerObject(GJBaseGameLayer* layer, int uniqueID, std::vector<int> const* remapKeys) {
        if (!g_sim) EffectGameObject::triggerObject(layer, uniqueID, remapKeys);
    }
    void playTriggerEffect() { if (!g_sim) EffectGameObject::playTriggerEffect(); }
};

class $modify(RingObject) {
    static void onModify(auto& self) { runFirst(self, {"RingObject::triggerActivated", "RingObject::spawnCircle"}); }
    void triggerActivated(float x) { if (!g_sim) RingObject::triggerActivated(x); }
    void spawnCircle() { if (!g_sim) RingObject::spawnCircle(); }
};
