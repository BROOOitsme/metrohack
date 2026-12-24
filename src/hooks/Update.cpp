#include "App.hpp"
#include "core/Version.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/web.hpp>

using namespace geode::prelude;
using namespace metro;

// Asks MetroHack's website once per launch whether there is a newer version, and says
// so on the main menu. It sends nothing about you or your game, and downloads nothing.
// While site/address.txt is empty there is no website to ask, so none of this runs.

namespace {

constexpr std::string_view Site = METROHACK_SITE;
std::string g_newer; ///< the version on the website, if it is newer
bool g_asked = false, g_told = false;

void ask() {
    if (g_asked) return;
    g_asked = true;
    static async::TaskHolder<web::WebResponse> request;
    request.spawn(web::WebRequest().timeout(asp::Duration::fromSecs(10)).get(std::string(Site) + "/version.json"), [](web::WebResponse response) {
        if (!response.ok()) return log::info("no update check: the website answered {}", response.code());
        auto const json = response.json();
        if (!json) return;
        auto const version = (*json)["version"].asString().unwrapOr("");
        if (isNewer(version, App::get().version())) g_newer = version;
    });
}

void tell() {
    auto* scene = CCScene::get();
    if (g_told || g_newer.empty() || !scene || !scene->getChildByType<MenuLayer>(0)) return;
    if (scene->getChildByType<FLAlertLayer>(0)) return; // something else is asking already
    g_told = true;
    createQuickPopup("MetroHack", fmt::format("Version <cg>{}</c> is out. You have {}.", g_newer, App::get().version().substr(1)), "Later", "Update",
                     [](auto, bool update) {
                         if (update) web::openLinkInBrowser(std::string(Site) + "/#install");
                     });
}

} // namespace

class $modify(MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        static auto& check = option("general.interface", "updates");
        if (Site.empty() || g_told || !check.asBool()) return true;
        ask();
        // The answer can take a moment, and other pop-ups go first.
        runAction(CCRepeatForever::create(CCSequence::create(CCDelayTime::create(0.5f), CallFuncExt::create([] { tell(); }), nullptr)));
        return true;
    }
};
