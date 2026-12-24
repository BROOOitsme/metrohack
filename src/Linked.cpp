#include "Linked.hpp"
#include "App.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>

using namespace geode::prelude;

namespace metro::linked {

namespace {

constexpr auto AutoDeafen = "okayscylla.autodeafenplus";
constexpr auto ClickBetweenFrames = "syzzi.click_between_frames";

/// One value that lives in two places. Whichever side changed last wins.
template <class T>
struct Link {
    std::function<T()> ours;
    std::function<void(T)> setOurs;
    std::function<T()> theirs;
    std::function<void(T)> setTheirs;
    T last{};

    /// Theirs count at the start: that is where you set them up.
    void start() {
        last = theirs();
        setOurs(last);
    }
    bool sync() {
        if (T const now = ours(); now != last) {
            last = now;
            setTheirs(now);
            return false;
        }
        T const now = theirs();
        if (now == last) return false;
        last = now;
        setOurs(now);
        return true;
    }
};

std::vector<Link<bool>> g_flags;
std::vector<Link<int>> g_numbers;

auto ours(Feature& f) {
    return std::pair{std::function([&f] { return f.enabled; }), std::function([&f](bool on) { f.enabled = on; })};
}
auto ours(Option& o) {
    return std::pair{std::function([&o] { return o.asBool(); }), std::function([&o](bool on) { o.set(on); })};
}

/// `inverted` is for a setting that switches something off.
void linkFlag(auto& target, Mod* mod, std::string key, bool inverted = false) {
    auto [get, set] = ours(target);
    g_flags.push_back({get, set, [=] { return mod->getSettingValue<bool>(key) != inverted; },
                       [=](bool on) { mod->setSettingValue<bool>(key, on != inverted); }});
}

void linkNumber(Option& o, Mod* mod, std::string key) {
    g_numbers.push_back({[&o] { return o.asInt(); }, [&o](int v) { o.set(v); },
                         [=] { return int(mod->getSettingValue<int64_t>(key)); },
                         [=](int v) { mod->setSettingValue<int64_t>(key, v); }});
}

void linkGame(Feature& f, char const* variable) {
    auto [get, set] = ours(f);
    g_flags.push_back({get, set, [=] { return GameManager::get()->getGameVariable(variable); }, [=](bool on) {
        GameManager::get()->setGameVariable(variable, on);
        if (auto* play = PlayLayer::get()) play->updateGameSettings(); // as the game's own options do
    }});
}

/// The mod behind a row, or a greyed-out row that says what is missing.
Mod* modFor(Feature& row, char const* id, std::string const& name) {
    auto* mod = Loader::get()->getLoadedMod(id);
    if (!mod) row.missing = "This switches the Geode mod " + name + ", which is not installed or not turned on.";
    return mod;
}

} // namespace

void connect() {
    auto& deafen = feature("level.auto_deafen");
    if (auto* mod = modFor(deafen, AutoDeafen, "AutoDeafen+")) {
        linkFlag(deafen, mod, "enable");
        linkFlag(option("level.auto_deafen", "undeafen"), mod, "undeafen");
        linkFlag(option("level.auto_deafen", "pause"), mod, "pause_toggle");
        linkFlag(option("level.auto_deafen", "startpos"), mod, "startpos");
        linkFlag(option("level.auto_deafen", "practice"), mod, "practise");
        linkNumber(option("level.auto_deafen", "percent"), mod, "deafen_percentage");
        linkNumber(option("level.auto_deafen", "until"), mod, "undeafen_percentage");
    }
    auto& frames = feature("level.click_between_frames");
    if (auto* mod = modFor(frames, ClickBetweenFrames, "Click Between Frames")) {
        linkFlag(frames, mod, "soft-toggle", true);
        linkFlag(option("level.click_between_frames", "steps"), mod, "click-on-steps");
        linkFlag(option("level.click_between_frames", "safe_mode"), mod, "safe-mode");
    }
    linkGame(feature("level.click_between_steps"), "0176");
    linkGame(feature("level.click_on_steps"), "0128");
    for (auto& link : g_flags) link.start();
    for (auto& link : g_numbers) link.start();
}

void update() {
    bool changed = false;
    for (auto& link : g_flags) changed |= link.sync();
    for (auto& link : g_numbers) changed |= link.sync();
    if (changed) App::get().settingsChanged();
}

} // namespace metro::linked

/// AutoDeafen+ has to be switched on again for each level, in its own save. "Every Level"
/// answers for the levels where that was not done, without writing it there.
class $modify(PlayLayer) {
    static void onModify(auto& self) {
        // Around everything: AutoDeafen+ reads its save after the level has opened.
        (void)self.setHookPriority("PlayLayer::init", Priority::First);
    }

    bool init(GJGameLevel* level, bool dontCreateObjects) {
        static auto& deafen = metro::feature("level.auto_deafen");
        static auto& every = metro::option("level.auto_deafen", "every");
        static auto& from = metro::option("level.auto_deafen", "percent");
        static auto& until = metro::option("level.auto_deafen", "until");
        auto* mod = Loader::get()->getLoadedMod(metro::linked::AutoDeafen);
        if (!mod || !level || !deafen.active() || !every.asBool()) return PlayLayer::init(level, dontCreateObjects);

        auto& save = mod->getSaveContainer();
        auto const id = std::to_string(level->m_levelID.value());
        if (save[id]["_e"].asBool().unwrapOr(false)) return PlayLayer::init(level, dontCreateObjects);
        auto const own = save.contains(id) ? std::optional(save[id]) : std::nullopt;
        // It does nothing at all unless the second number is the larger one.
        save[id] = matjson::makeObject({{"_e", true}, {"_d", from.asInt()}, {"_u", std::max(until.asInt(), from.asInt() + 1)}});
        bool const opened = PlayLayer::init(level, dontCreateObjects);
        if (own) save[id] = *own;
        else save.erase(id);
        return opened;
    }
};
