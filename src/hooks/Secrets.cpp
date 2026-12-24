#include "App.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/CreatorLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/GameManager.hpp>
#include <Geode/modify/GameStatsManager.hpp>
#include <Geode/modify/LevelPage.hpp>
#include <Geode/modify/OptionsLayer.hpp>
#include <Geode/modify/SecretLayer2.hpp>
#include <Geode/modify/SecretRewardsLayer.hpp>
#include <Geode/modify/SongInfoLayer.hpp>

#include <array>
#include <string_view>

using namespace geode::prelude;
using namespace metro;

namespace {

/// Answers the one question a locked door asks, once. The room behind it, and your
/// save, only ever see your real numbers.
struct Pass {
    static inline Pass* current = nullptr;
    std::string_view key;
    bool isStat;
    Pass* before;
    Pass(bool on, std::string_view key, bool isStat) : key(key), isStat(isStat), before(current) {
        if (on) current = this;
    }
    ~Pass() { current = before; }

    static bool use(char const* key, bool isStat) {
        if (!current || !key || current->isStat != isStat || current->key != key) return false;
        current = nullptr;
        return true;
    }
};

bool g_basement = false;    ///< the door to the Basement is being used
bool g_customMusic = false; ///< a menu or practice song is being picked

} // namespace

class $modify(GameStatsManager) {
    int getStat(char const* key) {
        int const real = GameStatsManager::getStat(key);
        return Pass::use(key, true) ? std::max(real, 1000) : real;
    }
};

class $modify(GameManager) {
    bool getUGV(char const* key) {
        // Two questions in a row: "have you tried the door" and "is it open".
        if (g_basement && key && (std::string_view(key) == "7" || std::string_view(key) == "8")) return true;
        return Pass::use(key, false) || GameManager::getUGV(key);
    }
};

class $modify(CreatorLayer) {
    void onTreasureRoom(CCObject* sender) {
        static auto& open = feature("bypass.treasure_room");
        Pass pass(open.active(), "5", false); // "the door has been unlocked"
        CreatorLayer::onTreasureRoom(sender);
    }
    void onSecretVault(CCObject* sender) {
        static auto& open = feature("bypass.vaults");
        Pass pass(open.active(), "13", true); // diamonds, for the Vault of Secrets
        CreatorLayer::onSecretVault(sender);
    }
};

class $modify(SecretRewardsLayer) {
    void onShop(CCObject* sender) {
        static auto& open = feature("bypass.shops");
        // "You have met this shopkeeper", by the shop's number.
        constexpr std::array<std::string_view, 5> met{"", "11", "20", "35", "34"};
        auto const shop = static_cast<size_t>(sender ? sender->getTag() : 0);
        bool const known = shop > 0 && shop < met.size();
        Pass pass(open.active() && known, known ? met[shop] : "", false);
        SecretRewardsLayer::onShop(sender);
    }
};

class $modify(LevelPage) {
    void addSecretDoor() {
        static auto& open = feature("bypass.keymaster");
        Pass pass(open.active(), "6", false); // "the door has appeared"
        LevelPage::addSecretDoor();
    }
    void onSecretDoor(CCObject* sender) {
        static auto& open = feature("bypass.keymaster");
        g_basement = open.active();
        LevelPage::onSecretDoor(sender);
        g_basement = false;
    }
};

class $modify(GameStatsManager) {
    bool isItemUnlocked(UnlockType type, int id) {
        constexpr int MusicCustomizer = 16;
        return (g_customMusic && type == UnlockType::GJItem && id == MusicCustomizer) ||
            GameStatsManager::isItemUnlocked(type, id);
    }
};

class $modify(SongInfoLayer) {
    struct Unlocked {
        Unlocked() {
            static auto& unlock = feature("bypass.music_customizer");
            g_customMusic = unlock.active();
        }
        ~Unlocked() { g_customMusic = false; }
    };
    void onMenuMusic(CCObject* sender) {
        Unlocked unlocked;
        SongInfoLayer::onMenuMusic(sender);
    }
    void onPracticeMusic(CCObject* sender) {
        Unlocked unlocked;
        SongInfoLayer::onPracticeMusic(sender);
    }
};

class $modify(GJBaseGameLayer) {
    bool shouldExitHackedLevel() {
        static auto& stay = feature("bypass.anti_kick");
        return !stay.active() && GJBaseGameLayer::shouldExitHackedLevel();
    }
};

class $modify(OptionsLayer) {
    void onSecretVault(CCObject* sender) {
        static auto& open = feature("bypass.vaults");
        Pass pass(open.active(), "12", true); // user coins, for The Vault
        OptionsLayer::onSecretVault(sender);
    }
};

class $modify(SecretLayer2) {
    void onDoor(CCObject* sender) {
        static auto& open = feature("bypass.vaults");
        Pass pass(open.active(), "4", false); // the key to the Chamber of Time
        SecretLayer2::onDoor(sender);
    }
    void onSecretLevel(CCObject* sender) {
        static auto& open = feature("bypass.challenge");
        Pass pass(open.active(), "13", true); // diamonds, for The Challenge
        SecretLayer2::onSecretLevel(sender);
    }
};
