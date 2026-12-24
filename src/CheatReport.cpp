#include "CheatReport.hpp"
#include "App.hpp"

#include <Geode/Geode.hpp>

#include <span>

#include "third_party/eclipse/modules.hpp"

// Cheat API's optional interface. Every call does nothing when it is not installed.
#define MY_MOD_ID "legowiifun.cheat_api"
#include <Geode/loader/EventExport.hpp>
namespace cheatAPIEvents {
GEODE_EVENT_EXPORT(void, setCheatingOne, (std::string str), (str));
GEODE_EVENT_EXPORT(void, endCheatingOne, (std::string str), (str));
} // namespace cheatAPIEvents
#undef MY_MOD_ID

using namespace geode::prelude;

namespace metro::cheatReport {

void connect() {
    for (auto& f : registry().all()) {
        if (f.impact != Impact::Cheat) continue;
        if (f.kind == Kind::Toggle) {
            eclipse::modules::registerCheat("MetroHack: " + f.name, [&f] { return f.active(); });
        } else if (f.id == "level.complete") {
            // An action is over at once, but the attempt it finished stays cheated.
            eclipse::modules::registerCheat("MetroHack: " + f.name, [] { return App::get().session.completedInstantly; });
        }
    }
}

bool shownElsewhere() {
    static bool const eclipse = Loader::get()->isModLoaded("eclipse.eclipse-menu");
    return eclipse;
}

void update() {
    // Cheat API counts how many mods are cheating, so report each change exactly once.
    static bool reported = false;
    bool const cheating = registry().anyCheatActive() || App::get().safety.tainted();
    if (cheating == reported) return;
    reported = cheating;
    // One by one: in Cheat API 1.2.4 the calls meant for all rulesets have no effect.
    for (auto const* ruleset : {"ROBTOP", "DEMONLIST", "GDDL", "MODMAKEROPINION", "AREDL", "PEMONLIST"}) {
        if (cheating) cheatAPIEvents::setCheatingOne(ruleset);
        else cheatAPIEvents::endCheatingOne(ruleset);
    }
}

} // namespace metro::cheatReport
