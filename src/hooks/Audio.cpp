#include "App.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/FMODAudioEngine.hpp>

#include <cstring>
#include <memory>

using namespace geode::prelude;
using namespace metro;

namespace {

/// A song read whole, which FMOD then plays as if it were the file.
struct SongInMemory {
    ByteVector bytes;
    size_t position = 0;

    static FMOD_RESULT F_CALL open(char const* path, unsigned int* size, void** handle, void*) {
        auto bytes = file::readBinary(path);
        if (!bytes) return FMOD_ERR_FILE_NOTFOUND;
        auto song = std::make_unique<SongInMemory>(std::move(bytes).unwrap());
        *size = static_cast<unsigned int>(song->bytes.size());
        *handle = song.release();
        return FMOD_OK;
    }
    static FMOD_RESULT F_CALL close(void* handle, void*) {
        delete static_cast<SongInMemory*>(handle);
        return FMOD_OK;
    }
    static FMOD_RESULT F_CALL read(void* handle, void* out, unsigned int wanted, unsigned int* got, void*) {
        auto& song = *static_cast<SongInMemory*>(handle);
        auto const count = std::min<size_t>(wanted, song.bytes.size() - song.position);
        std::memcpy(out, song.bytes.data() + song.position, count);
        song.position += count;
        *got = static_cast<unsigned int>(count);
        return count < wanted ? FMOD_ERR_FILE_EOF : FMOD_OK;
    }
    static FMOD_RESULT F_CALL seek(void* handle, unsigned int position, void*) {
        auto& song = *static_cast<SongInMemory*>(handle);
        if (position > song.bytes.size()) return FMOD_ERR_FILE_COULDNOTSEEK;
        song.position = position;
        return FMOD_OK;
    }
};

} // namespace

class $modify(FMODAudioEngine) {
    FMOD::Sound* createStream(std::string path) {
        static auto& memory = feature("universal.audio_memory");
        if (!memory.active()) return FMODAudioEngine::createStream(path);
        auto const full = std::string(CCFileUtils::get()->fullPathForFilename(path.c_str(), false));

        // What the game does, except for where the bytes come from.
        constexpr FMOD_MODE Mode = 0x0801400A;
        FMOD_CREATESOUNDEXINFO info{};
        info.cbsize = sizeof(info);
        info.suggestedsoundtype = path.ends_with(".ogg") ? FMOD_SOUND_TYPE_OGGVORBIS : FMOD_SOUND_TYPE_MPEG;
        info.fileuseropen = SongInMemory::open;
        info.fileuserclose = SongInMemory::close;
        info.fileuserread = SongInMemory::read;
        info.fileuserseek = SongInMemory::seek;
        FMOD::Sound* sound = nullptr;
        if (m_system->createStream(full.c_str(), Mode, &info, &sound) != FMOD_OK || !sound) {
            return FMODAudioEngine::createStream(path);
        }
        m_lastResult = FMOD_OK;
        sound->setLoopCount(0);
        return sound;
    }

    void update(float dt) {
        static auto& everyFrame = feature("cosmetic.classic_pulse");
        // The game listens to the music again once this has counted up to a 60th of a second.
        if (everyFrame.active()) m_audioState.m_interval = std::max(m_audioState.m_interval, 1.f / 60 + 0.0001f);
        FMODAudioEngine::update(dt);
    }
};
