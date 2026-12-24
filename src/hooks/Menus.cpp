#include "App.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/CCTextInputNode.hpp>
#include <Geode/modify/CustomSongWidget.hpp>
#include <Geode/modify/CCTransitionScene.hpp>
#include <Geode/modify/EndLevelLayer.hpp>
#include <Geode/modify/GameManager.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>
#include <Geode/modify/LevelPage.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/SliderTouchLogic.hpp>
#include <Geode/ui/Popup.hpp>

using namespace geode::prelude;
using namespace metro;

namespace {

/// Runs `proceed` right away, or after a yes when `ask` is on.
void confirm(bool ask, char const* question, char const* yes, std::function<void()> proceed) {
    if (!ask) return proceed();
    createQuickPopup("MetroHack", question, "Cancel", yes, [proceed = std::move(proceed)](FLAlertLayer*, bool accepted) {
        if (accepted) proceed();
    });
}

} // namespace

class $modify(CCTransitionScene) {
    bool initWithDuration(float seconds, CCScene* scene) {
        static auto& none = feature("universal.no_transition");
        static auto& custom = feature("universal.transition");
        static auto& speed = option("universal.transition", "speed");
        if (none.active()) seconds = 0.001f; // not 0: the fade divides by it
        else if (custom.active()) seconds /= speed.asFloat();
        return CCTransitionScene::initWithDuration(seconds, scene);
    }
};

class $modify(EndLevelLayer) {
    char const* getEndText() {
        static auto& off = feature("interface.hide_end_text");
        return off.active() ? "" : EndLevelLayer::getEndText();
    }
};

class $modify(PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        static auto& hide = feature("interface.hide_pause");
        if (hide.active()) this->setVisible(false);
    }
    void onQuit(CCObject* sender) {
        static auto& ask = feature("level.confirm_exit");
        confirm(ask.active(), "Leave this level?", "Leave", [this, sender] { PauseLayer::onQuit(sender); });
    }
    void onRestart(CCObject* sender) {
        static auto& ask = feature("level.confirm_reset");
        confirm(ask.active(), "Restart?", "Restart", [this, sender] { PauseLayer::onRestart(sender); });
    }
    void onRestartFull(CCObject* sender) {
        static auto& ask = feature("level.confirm_full_reset");
        confirm(ask.active(), "Restart from the beginning?", "Restart", [this, sender] { PauseLayer::onRestartFull(sender); });
    }
    void onPracticeMode(CCObject* sender) {
        static auto& ask = feature("level.confirm_practice");
        confirm(ask.active(), "Enter practice mode?", "Practice", [this, sender] { PauseLayer::onPracticeMode(sender); });
    }
    void onNormalMode(CCObject* sender) {
        static auto& ask = feature("level.confirm_normal");
        confirm(ask.active(), "Leave practice mode? Your checkpoints will be lost.", "Leave",
                [this, sender] { PauseLayer::onNormalMode(sender); });
    }
};

class $modify(LevelInfoLayer) {
    void onPlay(CCObject* sender) {
        static auto& popup = feature("safety.popup");
        confirm(
            popup.active() && registry().anyCheatActive(),
            App::get().cheatedRunsAreBlocked() ? "Cheats are on. Progress <cg>will not be saved</c>."
                                               : "Cheats are on and Safe Mode is off. Progress <cr>will be saved</c>.",
            "Play", [this, sender] { LevelInfoLayer::onPlay(sender); }
        );
    }
};

class $modify(GameManager) {
    bool isIconUnlocked(int id, IconType type) {
        static auto& unlock = feature("bypass.icons");
        return unlock.active() || GameManager::isIconUnlocked(id, type);
    }
    bool isColorUnlocked(int id, UnlockType type) {
        static auto& unlock = feature("bypass.icons");
        return unlock.active() || GameManager::isColorUnlocked(id, type);
    }
};

/// Drops a main level's coin requirement for the duration of one call, so nothing
/// about the unlock can end up in the save.
struct ScopedNoCoins {
    GJGameLevel* level;
    int required;
    explicit ScopedNoCoins(GJGameLevel* level) : level(level), required(level ? level->m_requiredCoins : 0) {
        static auto& unlock = feature("bypass.main_levels");
        if (level && unlock.active()) level->m_requiredCoins = 0;
    }
    ~ScopedNoCoins() { if (level) level->m_requiredCoins = required; }
};

class $modify(LevelPage) {
    void updateDynamicPage(GJGameLevel* level) {
        ScopedNoCoins guard(level);
        LevelPage::updateDynamicPage(level);
    }
    void onPlay(CCObject* sender) {
        ScopedNoCoins guard(m_level);
        LevelPage::onPlay(sender);
    }
};

class $modify(SliderTouchLogic) {
    void ccTouchMoved(CCTouch* touch, CCEvent* event) {
        static auto& free = feature("bypass.sliders");
        // Only used here, to stop the thumb at the ends.
        float const length = m_length;
        if (free.active()) m_length = 1'000'000.f;
        SliderTouchLogic::ccTouchMoved(touch, event);
        m_length = length;
    }
};

class $modify(CustomSongWidget) {
    struct Fields {
        int requested = 0; // once per song, so a failed download is not repeated
    };
    void updateSongInfo() {
        CustomSongWidget::updateSongInfo();
        static auto& download = feature("level.auto_song");
        if (!download.active() || !typeinfo_cast<LevelInfoLayer*>(getParent())) return;
        if (!m_downloadBtn || !m_downloadBtn->isVisible() || m_fields->requested == m_customSongID) return;
        m_fields->requested = m_customSongID;
        startDownload();
    }
};

class $modify(CCTextInputNode) {
    bool onTextFieldInsertText(CCTextFieldTTF* field, char const* text, int length, enumKeyCodes key) {
        static auto& anyLength = feature("bypass.text_length");
        static auto& anyCharacter = feature("bypass.characters");
        // Lifted for this one keystroke, so turning the bypass off needs no clean-up.
        int const oldLength = m_maxLabelLength;
        std::string const oldAllowed = m_allowedChars;
        if (anyLength.active()) m_maxLabelLength = 1'000'000;
        if (anyCharacter.active()) {
            std::string all;
            for (char c = ' '; c <= '~'; ++c) all += c;
            m_allowedChars = all;
        }
        bool const result = CCTextInputNode::onTextFieldInsertText(field, text, length, key);
        m_maxLabelLength = oldLength;
        m_allowedChars = oldAllowed;
        return result;
    }
};
