#include "App.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include <algorithm>
#include <random>

using namespace geode::prelude;
using namespace metro;

namespace {

constexpr float Stays = 0.55f, Fades = 0.35f; ///< seconds

/// Your own file if there is one, else the one that comes with the mod.
std::string pick(std::initializer_list<char const*> own, char const* fallback) {
    for (auto const* name : own) {
        auto const path = Mod::get()->getConfigDir() / name;
        if (path.exists()) return path.string();
    }
    return (Mod::get()->getResourcesDir() / fallback).string();
}

std::string picture() { return pick({"jumpscare.png", "jumpscare.jpg"}, "jumpscare.png"); }
std::string scream() { return pick({"jumpscare.ogg", "jumpscare.mp3", "jumpscare.wav"}, "jumpscare.ogg"); }

/// Loading takes long enough to make the game stutter, so it happens before the attempt.
void prepare() {
    CCTextureCache::get()->addImage(picture().c_str(), false);
    FMODAudioEngine::get()->preloadEffect(scream());
}

bool rollDice() {
    static auto& chance = option("level.jumpscare", "chance");
    // Its own dice: using the game's would change what random triggers do.
    static std::mt19937 dice{std::random_device{}()};
    return std::uniform_int_distribution(1, 100)(dice) <= chance.asInt();
}

void scare() {
    static auto& sound = option("level.jumpscare", "sound");
    auto* scene = CCScene::get();
    constexpr char const* ID = "jumpscare"_spr;
    if (!scene || scene->getChildByID(ID)) return;

    auto const size = CCDirector::get()->getWinSize();
    auto* cover = CCLayerColor::create({0, 0, 0, 255});
    cover->setID(ID);
    cover->setZOrder(scene->getHighestChildZ() + 1);
    if (auto* face = CCSprite::create(picture().c_str())) {
        float const fit = size.height / std::max(face->getContentHeight(), 1.f);
        face->setPosition(size / 2);
        face->setScale(fit * 0.35f);
        face->runAction(CCSequence::create(CCEaseOut::create(CCScaleTo::create(0.09f, fit * 1.25f), 2.f),
                                           CCScaleTo::create(Stays, fit * 1.5f), nullptr));
        face->runAction(CCSequence::create(CCDelayTime::create(Stays), CCFadeOut::create(Fades), nullptr));
        cover->addChild(face);
    }
    cover->runAction(CCSequence::create(CCDelayTime::create(Stays), CCFadeOut::create(Fades),
                                        CCRemoveSelf::create(), nullptr));
    scene->addChild(cover);
    // Goes through the game, so its own sound effect volume applies.
    if (sound.asBool()) FMODAudioEngine::get()->playEffect(scream());
}

} // namespace

class $modify(PlayLayer) {
    struct Fields {
        bool armed = false; ///< the chosen moment is still ahead in this attempt
    };

    static float target(bool platformer) {
        static auto& percent = option("level.jumpscare", "percent");
        static auto& seconds = option("level.jumpscare", "seconds");
        return (platformer ? seconds : percent).asFloat();
    }

    float reached() {
        return m_isPlatformer ? static_cast<float>(App::get().session.attemptTime) : getCurrentPercent();
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        static auto& on = feature("level.jumpscare");
        if (on.active()) prepare();
        // A StartPos or checkpoint past the target must not scare on every respawn.
        m_fields->armed = reached() < target(m_isPlatformer);
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        static auto& on = feature("level.jumpscare");
        if (!on.active() || !m_fields->armed || !m_player1 || m_player1->m_isDead) return;
        if (reached() < target(m_isPlatformer)) return;
        m_fields->armed = false;
        if (rollDice()) scare();
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        bool const before = player && player->m_isDead;
        PlayLayer::destroyPlayer(player, object);
        static auto& on = feature("level.jumpscare");
        // Noclip may have saved the player.
        if (!on.active() || before || !player || !player->m_isDead) return;
        if (target(m_isPlatformer) <= 0 && rollDice()) scare();
    }
};
