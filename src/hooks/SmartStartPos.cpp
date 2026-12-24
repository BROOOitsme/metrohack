#include "App.hpp"
#include "core/StartPos.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include <algorithm>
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

} // namespace

class $modify(SmartStartPosLayer, PlayLayer) {
    struct Fields {
        std::vector<Portal> portals;
        bool scanned = false;
        std::unordered_map<int, int> lent; ///< per StartPos: which of our settings its snapshot was made with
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

    void resetLevel() {
        static auto& smart = feature("level.smart_startpos");
        static auto& freshCamera = feature("cosmetic.startpos_camera");
        auto* settings = m_startPosObject ? m_startPosObject->m_startSettings : nullptr;
        if (!settings) return PlayLayer::resetLevel();
        // Platformer levels are not played left to right, so position says nothing there.
        bool const lendState = smart.active() && m_levelSettings && !m_isPlatformer;
        bool const lendCamera = freshCamera.active();
        int const id = m_startPosObject->m_uniqueID;
        int const lent = int(lendState) + 2 * int(lendCamera);
        if (auto& before = m_fields->lent[id]; before != lent) {
            before = lent;
            forgetSnapshot(id);
        }

        // Only lent to the game while it restarts, so the StartPos keeps its own settings.
        auto const own = read(settings);
        bool const ownCamera = settings->m_resetCamera;
        if (lendState) write(settings, stateAt(read(m_levelSettings), portals(), m_startPosObject->getPositionX()));
        if (lendCamera) settings->m_resetCamera = true;
        PlayLayer::resetLevel();
        write(settings, own);
        settings->m_resetCamera = ownCamera;
    }
};
