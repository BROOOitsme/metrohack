#include "App.hpp"
#include "IconLooks.hpp"
#include "RandomLook.hpp"

#include <Geode/modify/PlayerObject.hpp>

#include <array>
#include <random>

using namespace geode::prelude;
using namespace metro;

namespace {

std::array<int, 16> g_icons{};

std::mt19937& dice() {
    static std::mt19937 generator{std::random_device{}()};
    return generator;
}

int swap(PlayerObject* player, looks::Mode mode, int chosen) {
    int const index = looks::playerIndex(player);
    if (chosen <= 0 || index < 0) return chosen;
    if (randomLook::active && PlayLayer::get()) {
        if (int const icon = g_icons[static_cast<size_t>(looks::iconType(mode))]; icon > 0) return icon;
    }
    return looks::active() ? looks::chosenIcon(index, mode) : chosen;
}

} // namespace

namespace metro::randomLook {

void roll() {
    auto* manager = GameManager::get();
    for (auto type : {IconType::Cube, IconType::Ship, IconType::Ball, IconType::Ufo, IconType::Wave, IconType::Swing, IconType::Jetpack}) {
        int const count = std::max(manager->countForType(type), 1);
        g_icons[static_cast<size_t>(type)] = std::uniform_int_distribution(1, count)(dice());
    }
}

ccColor3B color() {
    constexpr int Colors = 107; // how many the garage offers
    return GameManager::get()->colorForIdx(std::uniform_int_distribution(0, Colors - 1)(dice()));
}

void apply(PlayerObject* player) {
    auto* manager = GameManager::get();
    if (player->m_isBall) return player->updatePlayerRollFrame(manager->getPlayerBall());
    if (player->m_isDart) return player->updatePlayerDartFrame(manager->getPlayerDart());
    if (player->m_isSwing) return player->updatePlayerSwingFrame(manager->getPlayerSwing());
    if (player->m_isRobot || player->m_isSpider) return; // built from parts; these keep your own
    player->updatePlayerFrame(manager->getPlayerFrame());
    if (player->m_isShip && player->m_isPlatformer) player->updatePlayerJetpackFrame(manager->getPlayerJetpack());
    else if (player->m_isShip) player->updatePlayerShipFrame(manager->getPlayerShip());
    if (player->m_isBird) player->updatePlayerBirdFrame(manager->getPlayerBird());
}

} // namespace metro::randomLook

// The game asks for your chosen icon each time you change mode.
class $modify(PlayerObject) {
    void updatePlayerFrame(int frame) { PlayerObject::updatePlayerFrame(swap(this, looks::Mode::Cube, frame)); }
    void updatePlayerShipFrame(int frame) { PlayerObject::updatePlayerShipFrame(swap(this, looks::Mode::Ship, frame)); }
    void updatePlayerRollFrame(int frame) { PlayerObject::updatePlayerRollFrame(swap(this, looks::Mode::Ball, frame)); }
    void updatePlayerBirdFrame(int frame) { PlayerObject::updatePlayerBirdFrame(swap(this, looks::Mode::Ufo, frame)); }
    void updatePlayerDartFrame(int frame) { PlayerObject::updatePlayerDartFrame(swap(this, looks::Mode::Wave, frame)); }
    void updatePlayerSwingFrame(int frame) { PlayerObject::updatePlayerSwingFrame(swap(this, looks::Mode::Swing, frame)); }
    void updatePlayerJetpackFrame(int frame) { PlayerObject::updatePlayerJetpackFrame(swap(this, looks::Mode::Jetpack, frame)); }
};
