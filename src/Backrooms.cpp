#include "App.hpp"
#include "Backrooms.hpp"
#include "core/Backrooms.hpp"

#include <Geode/Geode.hpp>

#include <random>

using namespace geode::prelude;

namespace metro::backrooms {

namespace {

class Scene;
Scene* g_scene = nullptr;
double g_lastTouch = 0; ///< when noclip last saved a player from a block

/// Fills the screen, plays the lamps' hum and lets you walk around.
class Scene : public CCLayer {
public:
    static Scene* create(uint32_t seed) {
        auto* scene = new Scene(seed);
        if (scene->init()) {
            scene->autorelease();
            return scene;
        }
        delete scene;
        return nullptr;
    }

    void key(int code, bool down) {
        switch (code) {
            case KEY_W: case KEY_Up: case KEY_ArrowUp: m_input.forward = down; break;
            case KEY_S: case KEY_Down: case KEY_ArrowDown: m_input.back = down; break;
            case KEY_A: case KEY_Left: case KEY_ArrowLeft: m_input.left = down; break;
            case KEY_D: case KEY_Right: case KEY_ArrowRight: m_input.right = down; break;
            default: break;
        }
    }

private:
    explicit Scene(uint32_t seed) : m_rooms(seed) {}

    bool init() override {
        if (!CCLayer::init()) return false;
        m_rooms.render(m_pixels);
        constexpr int W = Backrooms::Width, H = Backrooms::Height;
        auto* texture = new CCTexture2D();
        texture->autorelease();
        if (!texture->initWithData(m_pixels.data(), kCCTexture2DPixelFormat_RGBA8888, W, H, {float(W), float(H)})) return false;
        texture->setAliasTexParameters();
        m_view = CCSprite::createWithTexture(texture);

        auto const size = CCDirector::get()->getWinSize();
        m_view->setPosition(size / 2);
        m_view->setScaleX(size.width / m_view->getContentWidth());
        m_view->setScaleY(size.height / m_view->getContentHeight());
        addChild(m_view);

        auto* hint = CCLabelBMFont::create("Walk with WASD or the arrows. Find the exit, or press Esc to wake up.", "chatFont.fnt");
        hint->setPosition({size.width / 2, 16});
        hint->runAction(CCSequence::create(CCDelayTime::create(6), CCFadeOut::create(1.5f), nullptr));
        addChild(hint);
        auto* dark = CCLayerColor::create({0, 0, 0, 255});
        dark->runAction(CCSequence::create(CCFadeOut::create(1.2f), CCRemoveSelf::create(), nullptr));
        addChild(dark);
        scheduleUpdate();
        return true;
    }

    void onEnter() override {
        CCLayer::onEnter();
        auto* engine = FMODAudioEngine::get();
        if (!engine || !engine->m_system) return;
        engine->m_backgroundMusicChannel->getPaused(&m_musicWasPaused);
        engine->m_backgroundMusicChannel->setPaused(true);
        auto const path = (Mod::get()->getResourcesDir() / "hum.ogg").string();
        if (engine->m_system->createSound(path.c_str(), FMOD_LOOP_NORMAL | FMOD_CREATESAMPLE, nullptr, &m_sound) != FMOD_OK) return;
        FMOD::Channel* channel = nullptr;
        if (engine->m_system->playSound(m_sound, nullptr, true, &channel) == FMOD_OK && channel) {
            channel->setVolume(0.35f * engine->m_sfxVolume);
            channel->setPaused(false);
        }
    }

    void onExit() override {
        if (m_sound) m_sound->release(); // stops it as well
        m_sound = nullptr;
        auto* play = PlayLayer::get();
        if (auto* engine = FMODAudioEngine::get(); engine && engine->m_backgroundMusicChannel) {
            engine->m_backgroundMusicChannel->setPaused(m_musicWasPaused || (play && play->m_isPaused));
        }
        if (g_scene == this) g_scene = nullptr;
        g_lastTouch = now(); // you are still in the block that brought you here
        CCLayer::onExit();
    }

    void update(float dt) override {
        m_rooms.update(dt, App::get().menuOpen() ? Backrooms::Input{} : m_input);
        if (m_rooms.escaped()) return leave();
        m_rooms.render(m_pixels);
        ccGLBindTexture2D(m_view->getTexture()->getName());
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, Backrooms::Width, Backrooms::Height, GL_RGBA, GL_UNSIGNED_BYTE, m_pixels.data());
    }

    Backrooms m_rooms;
    Backrooms::Input m_input;
    std::vector<uint8_t> m_pixels;
    CCSprite* m_view = nullptr;
    FMOD::Sound* m_sound = nullptr;
    bool m_musicWasPaused = false;
};

std::mt19937& dice() {
    // Its own: using the game's would change what random triggers do.
    static std::mt19937 generator{std::random_device{}()};
    return generator;
}

bool isBlock(GameObject* object) {
    auto const type = object->m_objectType;
    return type == GameObjectType::Solid || type == GameObjectType::Slope || type == GameObjectType::Breakable;
}

/// Falling out of the level also comes without an object, so look for a block.
bool insideBlock(PlayLayer* play, PlayerObject* player) {
    auto const& blocks = play->m_solidCollisionObjects;
    auto const count = std::min(blocks.size(), static_cast<size_t>(std::max(play->m_solidCollisionObjectsCount, 0)));
    for (size_t i = 0; i < count; ++i) {
        if (blocks[i] && isBlock(blocks[i]) && blocks[i]->getObjectRect().intersectsRect(player->getObjectRect())) return true;
    }
    return false;
}

} // namespace

bool active() { return g_scene != nullptr; }

void enter() {
    auto* scene = CCScene::get();
    if (g_scene || !scene || !PlayLayer::get()) return;
    auto* rooms = Scene::create(dice()());
    if (!rooms) return;
    App::get().releaseButtons();
    g_scene = rooms;
    scene->addChild(rooms, scene->getHighestChildZ() + 1);
}

void leave() {
    if (!g_scene) return;
    auto* scene = CCScene::get();
    g_scene->removeFromParent(); // tidies up in onExit
    if (!scene) return;
    auto* flash = CCLayerColor::create({255, 255, 255, 255});
    flash->runAction(CCSequence::create(CCFadeOut::create(0.8f), CCRemoveSelf::create(), nullptr));
    scene->addChild(flash, scene->getHighestChildZ() + 1);
}

bool key(int code, bool down) {
    static auto& menu = feature("general.menu");
    if (!g_scene) return false;
    if (!down) g_scene->key(code, false); // even with the menu open, or you would walk on
    if (code == menu.key || App::get().menuOpen()) return false;
    if (code == KEY_Escape) {
        if (down) queueInMainThread([] { leave(); });
    } else {
        g_scene->key(code, down);
    }
    return true;
}

void touched(PlayLayer* play, PlayerObject* player, GameObject* object) {
    static auto& wanted = option("level.noclip", "backrooms");
    if (!wanted.asBool() || g_scene || (object ? !isBlock(object) : !insideBlock(play, player))) return;
    // You touch a block in every step you are inside it. That is one try, not hundreds.
    bool const same = now() - g_lastTouch < 0.25;
    g_lastTouch = now();
    if (same || std::uniform_int_distribution(1, std::max(oneIn, 1))(dice()) != 1) return;
    // Not from here: the game is in the middle of moving the player.
    queueInMainThread([play = Ref(play)] {
        if (PlayLayer::get() == play && !play->m_isPaused && !play->m_hasCompletedLevel) enter();
    });
}

} // namespace metro::backrooms
