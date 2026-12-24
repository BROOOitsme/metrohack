// Auto Music Sync: puts the song back in step with the level after a hitch.

#include "App.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include <algorithm>
#include <cmath>

using namespace geode::prelude;
using namespace metro;

class $modify(MusicSyncLayer, PlayLayer) {
    struct Fields {
        double nextCheck = 0;
        int late = 0;                      ///< checks in a row that found the song out of step
        std::optional<bool> changesSong;   ///< the level has song triggers, so only it knows what should play
    };

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        static auto& sync = feature("level.music_sync");
        static auto& tolerance = option("level.music_sync", "tolerance");
        if (!sync.active() || m_isPaused || m_player1->m_isDead || m_levelEndAnimationStarted || m_hasCompletedLevel) return;
        auto& f = *m_fields.self();
        if (now() < f.nextCheck) return;
        f.nextCheck = now() + 0.25;

        auto const expected = expectedPosition();
        if (!expected) {
            f.late = 0;
            return;
        }
        auto* engine = FMODAudioEngine::get();
        double const drift = double(engine->getMusicTimeMS(0)) - *expected;
        // One odd reading is not drift: the sound card reports its position in steps.
        f.late = std::abs(drift) > tolerance.asInt() ? f.late + 1 : 0;
        if (f.late < 3) return;
        f.late = 0;
        engine->setMusicTimeMS(static_cast<unsigned>(*expected), true, 0);
    }

    /// Where the song should be, in milliseconds. Nothing if that cannot be known.
    std::optional<double> expectedPosition() {
        static auto& speedhack = feature("speedhack.speed");
        static auto& matchAudio = option("speedhack.speed", "audio");
        if (speedhack.active() && !matchAudio.asBool()) return {}; // apart on purpose
        if (m_isPracticeMode && !m_practiceMusicSync) return {};    // the practice song has its own time
        auto& changes = m_fields->changesSong;
        if (!changes) {
            changes = std::ranges::any_of(CCArrayExt<GameObject*>(m_objects), [](GameObject* object) {
                return object->m_objectID == 1934 || object->m_objectID == 3605;
            });
        }
        auto* engine = FMODAudioEngine::get();
        if (*changes || !engine->isMusicPlaying(0)) return {};
        double const at = (m_levelSettings->m_songOffset + m_gameState.m_levelTime) * 1000;
        if (at < 0 || at + 1000 > engine->getMusicLengthMS(0)) return {};
        return at;
    }
};
