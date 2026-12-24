#include "App.hpp"
#include "core/StartPos.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>

using namespace geode::prelude;
using namespace metro;

namespace {

StartState read(LevelSettingsObject* s) {
    return {s->m_startMode, static_cast<int>(s->m_startSpeed), s->m_startMini, s->m_startDual, s->m_isFlipped, s->m_mirrorMode};
}

void write(LevelSettingsObject* s, StartState const& state) {
    s->m_startMode = state.mode;
    s->m_startSpeed = static_cast<Speed>(state.speed);
    s->m_startMini = state.mini;
    s->m_startDual = state.dual;
    s->m_isFlipped = state.flipped;
    s->m_mirrorMode = state.mirrored;
}

/// How the player is right now, in the terms of a StartPos.
StartState stateOf(PlayLayer* play) {
    auto* p = play->m_player1;
    StartState s;
    s.mode = p->m_isShip ? 1 : p->m_isBall ? 2 : p->m_isBird ? 3 : p->m_isDart ? 4 : p->m_isRobot ? 5 : p->m_isSpider ? 6 : p->m_isSwing ? 7 : 0;
    constexpr std::pair<float, int> Speeds[] = {{0.7f, 1}, {0.9f, 0}, {1.1f, 2}, {1.3f, 3}, {1.6f, 4}};
    s.speed = std::ranges::min_element(Speeds, {}, [&](auto& each) { return std::abs(each.first - p->m_playerSpeed); })->second;
    s.mini = p->m_vehicleSize < 1;
    s.dual = play->m_gameState.m_isDualMode;
    s.flipped = p->m_isUpsideDown;
    s.mirrored = play->m_gameState.m_isFlipped;
    return s;
}

/// How the player was when passing each StartPos, until the game closes.
std::unordered_map<std::string, StartState> played;

} // namespace

class $modify(SmartStartPosLayer, PlayLayer) {
    /// What a StartPos was last started with. The game's snapshot of it holds the same.
    struct Lent {
        std::optional<StartState> state;
        bool camera = false;
        bool operator==(Lent const&) const = default;
    };
    struct Fields {
        std::vector<Portal> portals;
        bool scanned = false;
        std::unordered_map<int, Lent> lent; ///< by the StartPos's ID
        size_t level = 0;                   ///< tells levels, and versions of a level, apart
        float lastX = 0;
        bool sure = false; ///< this run began with a state that was not guessed
    };

    /// The game keeps a snapshot of each StartPos after its first use and never reads the settings again.
    void forgetSnapshot(int id) {
        if (m_checkpointsDict) m_checkpointsDict->removeObjectForKey(id);
    }

    std::vector<Portal> const& portals() {
        auto& f = *m_fields.self();
        if (!f.scanned && m_objects) {
            f.scanned = true;
            StartState ignored;
            for (auto* object : CCArrayExt<GameObject*>(m_objects)) {
                if (object->m_isNoTouch || !applyPortal(ignored, object->m_objectID)) continue;
                f.portals.push_back({object->getPositionX(), object->m_objectID});
            }
            std::ranges::stable_sort(f.portals, {}, &Portal::x);
        }
        return f.portals;
    }

    std::string keyOf(StartPosObject* object) {
        auto& level = m_fields->level;
        if (!level) level = std::hash<std::string>{}(std::string(m_level->m_levelName) + std::string(m_level->m_levelString)) | 1;
        return fmt::format("{} {:.0f} {:.0f}", level, object->getPositionX(), object->getPositionY());
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        static auto& smart = feature("level.smart_startpos");
        static auto& noclip = feature("level.noclip");
        auto& f = *m_fields.self();
        auto const at = m_player1->getPosition();
        float const before = std::exchange(f.lastX, at.x);
        if (!smart.active() || !f.sure || m_isPlatformer || m_player1->m_isDead || !m_startPosObjects) return;
        if (at.x <= before || at.x - before > 60) return; // standing still, respawned or teleported
        for (auto* object : CCArrayExt<StartPosObject*>(m_startPosObjects)) {
            auto const spot = object->getPosition();
            if (spot.x <= before || spot.x > at.x) continue;
            // Noclip can carry the player past portals, so there only a close pass counts.
            if (noclip.active() && std::abs(spot.y - at.y) > 90) continue;
            played[keyOf(object)] = stateOf(this);
        }
    }

    void resetLevel() {
        static auto& smart = feature("level.smart_startpos");
        static auto& freshCamera = feature("cosmetic.startpos_camera");
        auto& f = *m_fields.self();
        auto* settings = m_startPosObject ? m_startPosObject->m_startSettings : nullptr;
        if (!settings) {
            f.sure = true;
            PlayLayer::resetLevel();
            f.lastX = m_player1->getPositionX();
            return;
        }
        auto const own = read(settings);
        bool const ownCamera = settings->m_resetCamera;
        Lent now{.camera = freshCamera.active()};
        f.sure = own != StartState{};
        // Platformer levels are not played left to right, so position says nothing there.
        if (smart.active() && m_levelSettings && !m_isPlatformer) {
            auto const known = played.find(keyOf(m_startPosObject));
            auto const* seen = known == played.end() ? nullptr : &known->second;
            now.state = bestState(own, seen, read(m_levelSettings), portals(), m_startPosObject->getPositionX());
            f.sure |= seen != nullptr;
        }
        int const id = m_startPosObject->m_uniqueID;
        bool changed = false;
        if (auto& last = f.lent[id]; last != now) {
            last = now;
            forgetSnapshot(id);
            changed = true;
        }

        // Only lent to the game while it restarts, so the StartPos keeps its own settings.
        if (now.state) write(settings, *now.state);
        if (now.camera) settings->m_resetCamera = true;
        PlayLayer::resetLevel();
        write(settings, own);
        settings->m_resetCamera = ownCamera;
        f.lastX = m_player1->getPositionX();
        // The song normally comes back with the snapshot. Does nothing before the level has begun.
        if (changed) startMusic();
    }
};
