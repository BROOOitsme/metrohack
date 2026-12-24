#include "App.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/GameLevelManager.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/ShareLevelLayer.hpp>

using namespace geode::prelude;
using namespace metro;

namespace {

/// Changes a value for the duration of one call, so nothing about it ends up in the save.
template <class T>
class Lend {
public:
    Lend(bool on, T& target, int value) : m_target(target), m_own(target), m_on(on) {
        if (on) target = value;
    }
    ~Lend() {
        if (m_on) m_target = m_own;
    }
    Lend(Lend const&) = delete;
    Lend& operator=(Lend const&) = delete;

private:
    T& m_target;
    T m_own;
    bool m_on;
};

constexpr int FreeToCopy = 1; ///< the password of a level that anyone may copy

/// The level the editor should get instead of someone else's: a copy among your own.
GJGameLevel* editableCopy(GJGameLevel* level) {
    std::string objects = level->m_levelString;
    if (objects.empty() && level->m_levelType == GJLevelType::Main) {
        objects = LocalLevelManager::get()->getMainLevelString(level->m_levelID.value());
    }
    int const original = level->m_originalLevel.value() ? level->m_originalLevel.value() : level->m_levelID.value();
    // An untouched copy from last time will do.
    for (auto* mine : CCArrayExt<GJGameLevel*>(LocalLevelManager::get()->m_localLevels)) {
        if (mine->m_originalLevel.value() == original && std::string(mine->m_levelString) == objects) return mine;
    }
    auto* copy = GameLevelManager::get()->createNewLevel();
    copy->copyLevelInfo(level);
    copy->m_levelString = objects;
    copy->m_originalLevel = original;
    return copy;
}

} // namespace

class $modify(LevelInfoLayer) {
    static bool copyAny() {
        static auto& copy = feature("creator.copy");
        return copy.active();
    }
    bool init(GJGameLevel* level, bool challenge) {
        if (!level) return LevelInfoLayer::init(level, challenge);
        Lend password(copyAny(), level->m_password, FreeToCopy);
        return LevelInfoLayer::init(level, challenge);
    }
    void levelDownloadFinished(GJGameLevel* level) {
        if (!level) return LevelInfoLayer::levelDownloadFinished(level);
        Lend password(copyAny(), level->m_password, FreeToCopy);
        LevelInfoLayer::levelDownloadFinished(level);
    }
    void tryCloneLevel(CCObject* sender) {
        Lend password(copyAny(), m_level->m_password, FreeToCopy);
        LevelInfoLayer::tryCloneLevel(sender);
    }
};

class $modify(ShareLevelLayer) {
    void onShare(CCObject* sender) {
        static auto& verify = feature("creator.verify");
        Lend verified(verify.active(), m_level->m_isVerified, 1);
        ShareLevelLayer::onShare(sender);
    }
};

class $modify(GameLevelManager) {
    void uploadLevel(GJGameLevel* level) {
        static auto& noMark = feature("creator.no_c_mark");
        Lend original(noMark.active(), level->m_originalLevel, 0);
        GameLevelManager::uploadLevel(level);
    }
};

class $modify(PauseLayer) {
    static bool editAny() {
        static auto& edit = feature("creator.level_edit");
        return edit.active();
    }
    // The game gives this button to its moderators, for every level.
    void customSetup() {
        Lend moderator(editAny(), GameManager::get()->m_hasRP, 1);
        PauseLayer::customSetup();
    }
    void onEdit(CCObject* sender) {
        Lend moderator(editAny(), GameManager::get()->m_hasRP, 1);
        PauseLayer::onEdit(sender);
    }
    void goEdit() {
        auto* play = PlayLayer::get();
        if (!play || !editAny() || play->m_level->m_levelType == GJLevelType::Editor) return PauseLayer::goEdit();
        auto* own = play->m_level;
        play->m_level = editableCopy(own);
        PauseLayer::goEdit();
        play->m_level = own;
    }
};
