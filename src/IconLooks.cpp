// saved.json, "looks": { "linked": bool, "swapped": bool, "players": [{ "modes": [...], "wave": {...}, ... }] }
#include "IconLooks.hpp"

#include "App.hpp"

using namespace geode::prelude;

namespace metro::looks {

namespace {

constexpr auto Key = "looks";
bool g_chosen = false; ///< anything differs from the garage

matjson::Value save(Paint const& p) {
    auto colors = matjson::Value::array();
    for (auto c : p.colors) colors.push(c.r << 16 | c.g << 8 | c.b);
    return matjson::makeObject({{"kind", static_cast<int>(p.kind)}, {"index", p.index}, {"seconds", double(p.seconds)}, {"colors", colors}});
}
matjson::Value save(Override const& o) { return matjson::makeObject({{"on", o.on}, {"paint", save(o.paint)}}); }

int number(matjson::Value const& json, int low, int high, int fallback) {
    auto const v = json.asInt();
    return v ? static_cast<int>(std::clamp<std::int64_t>(v.unwrap(), low, high)) : fallback;
}

/// Anything unreadable keeps its default.
Paint readPaint(matjson::Value const& json) {
    Paint p;
    p.kind = static_cast<Paint::Kind>(number(json["kind"], 0, static_cast<int>(Paint::Kind::Fade3), 0));
    p.index = number(json["index"], 0, 106, 0);
    p.seconds = std::clamp(static_cast<float>(json["seconds"].asDouble().unwrapOr(p.seconds)), Paint::MinSeconds, Paint::MaxSeconds);
    for (size_t i = 0; i < p.colors.size(); ++i) {
        int const c = number(json["colors"][i], 0, 0xffffff, -1);
        if (c >= 0) p.colors[i] = {std::uint8_t(c >> 16), std::uint8_t(c >> 8), std::uint8_t(c)};
    }
    return p;
}
Override readOverride(matjson::Value const& json) { return {json["on"].asBool().unwrapOr(false), readPaint(json["paint"])}; }

matjson::Value save(Looks const& looks) {
    auto players = matjson::Value::array();
    for (auto const& p : looks.players) {
        auto modes = matjson::Value::array();
        for (auto const& m : p.modes) {
            modes.push(matjson::makeObject({{"icon", m.icon}, {"first", save(m.first)}, {"second", save(m.second)},
                                            {"glow", static_cast<int>(m.glow)}, {"glowPaint", save(m.glowPaint)}, {"extra", save(m.extra)}}));
        }
        players.push(matjson::makeObject({{"modes", modes}, {"wave", save(p.waveTrail)}, {"trailColor", save(p.trailColor)},
                                          {"ghost", save(p.ghost)}, {"particles", save(p.particles)}, {"dash", save(p.dash)},
                                          {"trail", p.trail}, {"shipFire", p.shipFire}, {"death", p.death}}));
    }
    return matjson::makeObject({{"linked", looks.linked}, {"swapped", looks.swapped}, {"players", players}});
}

Looks read(matjson::Value const& json) {
    Looks looks;
    if (!json.isObject()) return looks;
    looks.linked = json["linked"].asBool().unwrapOr(true);
    looks.swapped = json["swapped"].asBool().unwrapOr(true);
    for (size_t i = 0; i < looks.players.size(); ++i) {
        auto& p = looks.players[i];
        auto const& from = json["players"][i];
        for (size_t m = 0; m < p.modes.size(); ++m) {
            auto const& mode = from["modes"][m];
            p.modes[m] = {number(mode["icon"], 0, 9999, 0), readPaint(mode["first"]), readPaint(mode["second"]), readPaint(mode["glowPaint"]),
                          static_cast<Glow>(number(mode["glow"], 0, 2, 0)), readOverride(mode["extra"])};
        }
        p.waveTrail = readOverride(from["wave"]), p.trailColor = readOverride(from["trailColor"]);
        p.ghost = readOverride(from["ghost"]), p.particles = readOverride(from["particles"]), p.dash = readOverride(from["dash"]);
        p.trail = number(from["trail"], 0, 7, 0), p.shipFire = number(from["shipFire"], 0, 6, 0), p.death = number(from["death"], 0, 20, 0);
    }
    return looks;
}

bool differs(Looks const& looks) {
    static PlayerLook const garage;
    return looks.players[0] != garage || !looks.linked || !looks.swapped;
}

} // namespace

Looks& all() {
    static Looks looks = [] {
        auto made = read(Mod::get()->getSavedValue<matjson::Value>(Key));
        g_chosen = differs(made);
        return made;
    }();
    return looks;
}

void changed() {
    g_chosen = differs(all());
    Mod::get()->setSavedValue(Key, save(all()));
    refresh();
}

bool active() {
    static auto& on = feature("cosmetic.mode_icons");
    all(); // knows whether anything was chosen
    return on.active() && g_chosen;
}

IconType iconType(Mode mode) {
    constexpr IconType Types[] = {IconType::Cube, IconType::Ship,  IconType::Jetpack, IconType::Ball, IconType::Ufo,
                                  IconType::Wave, IconType::Robot, IconType::Spider,  IconType::Swing};
    return Types[static_cast<size_t>(mode)];
}

int playerIndex(PlayerObject* player) {
    auto* layer = player->m_gameLayer;
    if (!layer) return -1;
    // While the game is still making a player, it is the first one missing.
    if (player == layer->m_player1 || !layer->m_player1) return 0;
    if (player == layer->m_player2 || !layer->m_player2) return 1;
    return -1;
}

int garageIcon(Mode mode) { return GameManager::get()->activeIconForType(iconType(mode)); }

int chosenIcon(int player, Mode mode) {
    int const icon = all().of(player).modes[static_cast<size_t>(mode)].icon;
    // A number the game no longer has would show nothing at all.
    return icon > 0 && icon <= GameManager::get()->countForType(iconType(mode)) ? icon : garageIcon(mode);
}

ccColor3B color(Paint const& paint, int garage) {
    if (paint.kind == Paint::Kind::Own) return GameManager::get()->colorForIdx(garage);
    if (paint.kind == Paint::Kind::Palette) return GameManager::get()->colorForIdx(paint.index);
    return toCocos(shade(paint, now()));
}

Shown shown(int player, Mode mode) {
    auto* gm = GameManager::get();
    auto const& look = all().of(player).modes[static_cast<size_t>(mode)];
    int first = gm->getPlayerColor(), second = gm->getPlayerColor2();
    if (player == 1 && !all().linked) std::swap(first, second); // as the game does for Player 2
    Shown s;
    s.first = color(look.first, first);
    s.second = color(look.second, second);
    if (all().swaps(player)) std::swap(s.first, s.second);
    s.hasGlow = look.glow == Glow::Own ? gm->getPlayerGlow() : look.glow == Glow::On;
    s.glow = color(look.glowPaint, gm->getPlayerGlowColor());
    if (look.extra.on) s.extra = color(look.extra.paint, 12); // white
    return s;
}

void dress(SimplePlayer* icon, Shown const& look) {
    icon->setColors(look.first, look.second);
    if (look.hasGlow) icon->setGlowOutline(look.glow);
    else icon->disableGlowOutline();
    auto const extra = look.extra.value_or(ccWHITE);
    if (icon->m_detailSprite) icon->m_detailSprite->setColor(extra);
    for (GJRobotSprite* robot : {icon->m_robotSprite, static_cast<GJRobotSprite*>(icon->m_spiderSprite)}) {
        if (robot && robot->m_extraSprite) robot->m_extraSprite->setColor(extra);
    }
}

} // namespace metro::looks
