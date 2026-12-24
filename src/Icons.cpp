#include "Icons.hpp"

#include "App.hpp"

#include <Geode/Geode.hpp>

#include <vector>

using namespace geode::prelude;

namespace metro::icons {

namespace {

constexpr auto Key = "icons";

struct Choice {
    SeedValueRSV GameManager::* value;
    int reset; ///< what the game swaps a locked one for
};
/// Saved in this order. New ones go at the end.
constexpr Choice Choices[] = {
    {&GameManager::m_playerFrame, 1},       {&GameManager::m_playerShip, 1},   {&GameManager::m_playerBall, 1},
    {&GameManager::m_playerBird, 1},        {&GameManager::m_playerDart, 1},   {&GameManager::m_playerRobot, 1},
    {&GameManager::m_playerSpider, 1},      {&GameManager::m_playerSwing, 1},  {&GameManager::m_playerJetpack, 1},
    {&GameManager::m_playerStreak, 1},      {&GameManager::m_playerShipFire, 1},
    {&GameManager::m_playerDeathEffect, 1}, {&GameManager::m_playerColor, 0},  {&GameManager::m_playerColor2, 3},
    {&GameManager::m_playerGlowColor, -1}, // the second colour, whichever that was
};

bool unlocked() {
    static auto& unlock = feature("bypass.icons");
    return unlock.active();
}

} // namespace

void remember() {
    if (!unlocked()) return;
    auto* gm = GameManager::get();
    std::vector<int> chosen;
    for (auto const& choice : Choices) chosen.push_back((gm->*choice.value).value());
    Mod::get()->setSavedValue(Key, chosen);
}

void putBack() {
    if (!unlocked()) return;
    auto* gm = GameManager::get();
    auto const chosen = Mod::get()->getSavedValue<std::vector<int>>(Key);
    if (chosen.size() < std::size(Choices)) return;
    int const secondColour = gm->m_playerColor2.value();
    for (size_t i = 0; i < std::size(Choices); ++i) {
        auto& now = gm->*Choices[i].value;
        // Anything else was chosen since, perhaps while MetroHack was off.
        if (now.value() == (Choices[i].reset < 0 ? secondColour : Choices[i].reset)) now = chosen[i];
    }
}

} // namespace metro::icons
