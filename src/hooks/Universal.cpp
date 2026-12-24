// The game's own menus: lists, backgrounds, messages, volume and the icon on the title screen.

#include "App.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/AppDelegate.hpp>
#include <Geode/modify/CustomListView.hpp>
#include <Geode/modify/GJListLayer.hpp>
#include <Geode/modify/MenuGameLayer.hpp>
#include <Geode/modify/OptionsLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/TextAlertPopup.hpp>

using namespace geode::prelude;
using namespace metro;

namespace {

/// The game turns anything below 3% into silence. Runs after it did.
bool wantsLowVolume(CCObject* slider, float& volume) {
    static auto& low = feature("universal.low_volume");
    if (!low.active() || !slider) return false;
    volume = static_cast<SliderThumb*>(slider)->getValue();
    return volume > 0 && volume < 0.03f;
}

void setMusicVolume(CCObject* slider) {
    float volume = 0;
    auto* engine = FMODAudioEngine::get();
    if (!wantsLowVolume(slider, volume)) return;
    engine->m_musicVolume = volume;
    if (engine->m_backgroundMusicChannel) engine->m_backgroundMusicChannel->setVolume(volume);
}

void setEffectsVolume(CCObject* slider) {
    float volume = 0;
    auto* engine = FMODAudioEngine::get();
    if (!wantsLowVolume(slider, volume)) return;
    engine->m_sfxVolume = volume;
    if (engine->m_globalChannel) engine->m_globalChannel->setVolume(volume);
}

ccColor3B backgroundColor() {
    static auto& color = option("universal.background", "color");
    auto const c = color.asColor();
    return {uint8_t(c.r * 255), uint8_t(c.g * 255), uint8_t(c.b * 255)};
}

bool customBackground() {
    static auto& on = feature("universal.background");
    return on.active();
}

/// Nearly every menu has the same picture behind it, tinted by the menu itself.
void tintBackgrounds(CCNode* node, CCTexture2D* picture, int depth) {
    if (!node || depth == 0) return;
    for (auto* child : CCArrayExt<CCNode*>(node->getChildren())) {
        if (auto* sprite = typeinfo_cast<CCSprite*>(child); sprite && sprite->getTexture() == picture) {
            sprite->setColor(backgroundColor());
        }
        tintBackgrounds(child, picture, depth - 1);
    }
}

} // namespace

class $modify(AppDelegate) {
    void willSwitchToScene(CCScene* scene) {
        AppDelegate::willSwitchToScene(scene);
        if (!customBackground() || !scene || scene->getChildByType<PlayLayer>(0) || scene->getChildByType<LevelEditorLayer>(0)) return;
        tintBackgrounds(scene, CCTextureCache::get()->addImage("GJ_gradientBG.png", false), 3);
    }
};

class $modify(CustomListView) {
    static CustomListView* create(CCArray* entries, TableViewCellDelegate* delegate, float height, float width, int page,
                                  BoomListType type, float y) {
        static auto& compact = feature("universal.compact_lists");
        // The game's own small rows, which it uses for lists inside popups.
        if (compact.active() && type == BoomListType::Level) type = BoomListType::Level3;
        return CustomListView::create(entries, delegate, height, width, page, type, y);
    }

    void loadCell(TableViewCell* cell, int index) {
        CustomListView::loadCell(cell, index);
        static auto& clear = feature("universal.transparent_lists");
        if (clear.active() && cell && cell->m_backgroundLayer) cell->m_backgroundLayer->setOpacity(70);
    }
};

class $modify(GJListLayer) {
    bool init(BoomListView* list, char const* title, ccColor4B color, float width, float height, int type) {
        static auto& clear = feature("universal.transparent_lists");
        if (clear.active()) color.a = 50;
        return GJListLayer::init(list, title, color, width, height, type);
    }
};

class $modify(TextAlertPopup) {
    bool init(std::string text, float delay, float scale, int opacity, std::string font) {
        if (!TextAlertPopup::init(text, delay, scale, opacity, font)) return false;
        static auto& hide = feature("universal.no_alerts");
        if (hide.active()) setVisible(false); // it still removes itself in time
        return true;
    }
};

class $modify(OptionsLayer) {
    void musicSliderChanged(CCObject* sender) {
        OptionsLayer::musicSliderChanged(sender);
        setMusicVolume(sender);
    }
};

// The other volume sliders all run these two functions.
class $modify(PauseLayer) {
    void musicSliderChanged(CCObject* sender) {
        PauseLayer::musicSliderChanged(sender);
        setMusicVolume(sender);
    }
    void sfxSliderChanged(CCObject* sender) {
        PauseLayer::sfxSliderChanged(sender);
        setEffectsVolume(sender);
    }
};

class $modify(MenuGameLayer) {
    struct Fields {
        bool holding = false;
    };

    static bool playing() {
        static auto& on = feature("universal.menu_play");
        return on.active();
    }

    void tryJump(float dt) {
        if (!playing()) MenuGameLayer::tryJump(dt); // the game's own jumping
    }

    void letGo() {
        if (!std::exchange(m_fields->holding, false)) return;
        if (m_playerObject) m_playerObject->releaseButton(PlayerButton::Jump);
    }

    bool ccTouchBegan(CCTouch* touch, CCEvent* event) {
        // The game never lets a ball or spider jump here: there is no level for them to land on.
        bool const canJump = m_playerObject && !m_playerObject->m_isBall && !m_playerObject->m_isSpider;
        if (!playing() || !canJump || m_isDestroyingPlayer) return MenuGameLayer::ccTouchBegan(touch, event);
        m_fields->holding = true;
        m_playerObject->pushButton(PlayerButton::Jump);
        return true;
    }

    void update(float dt) {
        MenuGameLayer::update(dt);
        // Afterwards, so that even the quickest click lasts for one update.
        bool const aboveScreen = m_playerObject && m_playerObject->getPositionY() > CCDirector::get()->getWinSize().height;
        if (!CCEGLView::get()->m_bCaptured || aboveScreen) letGo(); // m_bCaptured: the mouse button is down
    }

    void resetPlayer() {
        letGo(); // the next icon may be a spider
        MenuGameLayer::resetPlayer();
    }

    void updateColor(float dt) {
        MenuGameLayer::updateColor(dt);
        if (customBackground() && m_backgroundSprite) m_backgroundSprite->setColor(backgroundColor());
    }
};
