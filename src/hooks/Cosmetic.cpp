#include "App.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/CCCircleWave.hpp>
#include <Geode/modify/CCMotionStreak.hpp>
#include <Geode/modify/CCParticleBatchNode.hpp>
#include <Geode/modify/CCParticleSystemQuad.hpp>
#include <Geode/modify/GameObject.hpp>
#include <Geode/modify/GhostTrailEffect.hpp>
#include <Geode/modify/HardStreak.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/modify/RingObject.hpp>
#include <Geode/modify/ShaderLayer.hpp>

#include <optional>
#include <utility>

using namespace geode::prelude;
using namespace metro;

namespace {
PlayerObject* g_keepsTrail = nullptr; ///< dies right now, and its wave trail stays

bool hidesParticles() {
    static auto& inLevels = feature("cosmetic.no_particles");
    static auto& everywhere = feature("cosmetic.no_particles_classic");
    return everywhere.active() || (inLevels.active() && PlayLayer::get());
}
}

class $modify(PlayerObject) {
    struct Fields {
        float spin = 0; ///< left over from being a ball
    };

    void toggleRollMode(bool enable, bool noEffects) {
        static auto& bug = feature("cosmetic.ball_rotation");
        // The game says twice that the ball is over. Only the first time is there still a spin to keep.
        if (enable) m_fields->spin = 0;
        else if (m_isBall && !m_isOnGround && bug.active() && PlayLayer::get()) m_fields->spin = m_rotationSpeed;
        PlayerObject::toggleRollMode(enable, noEffects);
    }
    void resetObject() {
        PlayerObject::resetObject();
        m_fields->spin = 0;
    }
    void loadFromCheckpoint(PlayerCheckpoint* checkpoint) {
        PlayerObject::loadFromCheckpoint(checkpoint);
        m_fields->spin = 0;
    }
    void updateRotation(float dt) {
        if (float const spin = std::exchange(m_fields->spin, 0.f)) {
            // The others turn to where they fly. The game stops this one as it lands.
            if (!m_isShip && !m_isBird && !m_isDart && !m_isSwing) {
                m_rotationSpeed = spin;
                m_isRotating = true;
            }
        }
        PlayerObject::updateRotation(dt);
    }

    void update(float dt) {
        PlayerObject::update(dt);
        static auto& noRobot = feature("cosmetic.no_robot_fire");
        static auto& noSwing = feature("cosmetic.no_swing_fire");
        static auto& noDash = feature("cosmetic.no_dash_fire");
        // The game shows these again whenever they are needed, so there is nothing to restore.
        auto hide = [](CCNode* node) { if (node) node->setVisible(false); };
        if (noRobot.active()) hide(m_robotFire);
        if (noSwing.active()) {
            hide(m_swingFireTop);
            hide(m_swingFireMiddle);
            hide(m_swingFireBottom);
        }
        if (noDash.active()) hide(m_dashFireSprite);

        static auto& frozen = feature("cosmetic.frozen_animations");
        if (frozen.active() && PlayLayer::get()) {
            for (CCAnimatedSprite* sprite : {static_cast<CCAnimatedSprite*>(m_robotSprite), static_cast<CCAnimatedSprite*>(m_spiderSprite)}) {
                if (!sprite || !sprite->m_animationManager) continue;
                sprite->stopTween();
                sprite->m_animationManager->stopAnimations();
            }
        }
    }

    bool pushButton(PlayerButton button) {
        static auto& jumpHack = feature("level.jump_hack");
        if (jumpHack.active() && button == PlayerButton::Jump && PlayLayer::get()) m_isOnGround = true;
        return PlayerObject::pushButton(button);
    }

    void playDeathEffect() {
        static auto& off = feature("cosmetic.no_death_effect");
        if (!off.active()) PlayerObject::playDeathEffect();
    }

    void playSpawnEffect() {
        static auto& off = feature("cosmetic.no_respawn_flash");
        if (!off.active()) PlayerObject::playSpawnEffect();
    }

    void playerDestroyed(bool noEffects) {
        static auto& keep = feature("cosmetic.wave_on_death");
        g_keepsTrail = keep.active() && m_isDart ? this : nullptr;
        PlayerObject::playerDestroyed(noEffects);
        g_keepsTrail = nullptr;
    }

    void fadeOutStreak2(float duration) {
        if (g_keepsTrail != this) PlayerObject::fadeOutStreak2(duration);
    }

    void spawnPortalCircle(ccColor3B color, float startRadius) {
        static auto& off = feature("cosmetic.no_portal_circle");
        if (!off.active()) PlayerObject::spawnPortalCircle(color, startRadius);
    }

    void playSpiderDashEffect(CCPoint from, CCPoint to) {
        static auto& off = feature("cosmetic.no_spider_dash");
        if (!off.active()) PlayerObject::playSpiderDashEffect(from, to);
    }
};

class $modify(HardStreak) {
    struct Fields {
        std::optional<ccBlendFunc> blend; ///< the game's own, while the trail is solid
    };

    /// The game adds the trail's light to what is behind it. Solid means it covers that instead.
    void updateBlend(bool solid) {
        constexpr ccBlendFunc Covering{GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA};
        auto& original = m_fields->blend;
        auto const now = getBlendFunc();
        if (solid && (now.src != Covering.src || now.dst != Covering.dst)) {
            original = now;
            setBlendFunc(Covering);
        } else if (!solid && original) {
            setBlendFunc(*original);
            original.reset();
        }
    }

    void updateStroke(float dt) {
        static auto& off = feature("cosmetic.no_wave_trail");
        static auto& solid = feature("cosmetic.solid_wave");
        static auto& pulse = feature("cosmetic.wave_pulse");
        static auto& pulseScale = option("cosmetic.wave_pulse", "scale");
        updateBlend(solid.active());
        if (off.active()) {
            this->clear();
            return;
        }
        // Put back afterwards: the game reuses these values, so changes would add up.
        bool const wasSolid = m_isSolid;
        float const oldPulse = m_pulseSize;
        if (solid.active()) m_isSolid = true;
        static auto& noPulse = feature("cosmetic.no_wave_pulse");
        constexpr float Loudest = 2.5f; // the game: 0.4 + 2.1 * how loud the song is, from 0 to 1
        if (noPulse.active()) m_pulseSize = Loudest;
        else if (pulse.active()) m_pulseSize = 1.f + (m_pulseSize - 1.f) * pulseScale.asFloat();
        HardStreak::updateStroke(dt);
        m_isSolid = wasSolid;
        m_pulseSize = oldPulse;
    }
};

class $modify(CCMotionStreak) {
    void draw() {
        static auto& off = feature("cosmetic.no_trail");
        static auto& offWave = feature("cosmetic.no_trail_wave");
        auto* play = PlayLayer::get();
        if (off.active() && play) return;
        if (offWave.active() && play && (isWaveTrail(play->m_player1) || isWaveTrail(play->m_player2))) return;
        CCMotionStreak::draw();
    }
    bool isWaveTrail(PlayerObject* player) {
        return player && player->m_isDart && static_cast<CCMotionStreak*>(this) == player->m_regularTrail;
    }
};

class $modify(GhostTrailEffect) {
    void trailSnapshot(float dt) {
        static auto& off = feature("cosmetic.no_ghost_trail");
        if (!off.active()) GhostTrailEffect::trailSnapshot(dt);
    }
};

class $modify(CCCircleWave) {
    void draw() {
        static auto& off = feature("cosmetic.no_circles");
        if (!off.active()) CCCircleWave::draw();
    }
};

class $modify(CCParticleSystemQuad) {
    void draw() {
        if (!hidesParticles()) CCParticleSystemQuad::draw();
    }
};

class $modify(CCParticleBatchNode) {
    void draw() {
        if (!hidesParticles()) CCParticleBatchNode::draw();
    }
};

class $modify(RingObject) {
    void spawnCircle() {
        static auto& off = feature("cosmetic.no_orb_ring");
        if (off.active() && PlayLayer::get()) return;
        RingObject::spawnCircle();
    }
};

class $modify(ShaderLayer) {
    void performCalculations() {
        static auto& off = feature("cosmetic.no_shaders");
        if (off.active()) {
            m_state.m_usesShaders = false;
            return;
        }
        ShaderLayer::performCalculations();
    }
};

class $modify(GameObject) {
    void activateObject() {
        // The game puts an object on screen here. Triggers have no picture in a level.
        static auto& layout = feature("level.layout");
        if (layout.active() && PlayLayer::get() && !m_isTrigger && m_objectType == GameObjectType::Decoration) return;
        GameObject::activateObject();
    }

    void addGlow(std::string frame) {
        static auto& off = feature("cosmetic.no_glow");
        if (off.active() && PlayLayer::get()) return;
        GameObject::addGlow(frame);
    }
};
