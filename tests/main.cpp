// Plain asserts, no framework, so the core builds anywhere with just a compiler.
#include "core/Backrooms.hpp"
#include "core/FrameLock.hpp"
#include "core/French.hpp"
#include "core/Looks.hpp"
#include "core/MenuLayout.hpp"
#include "core/Scatter.hpp"
#include "core/Feature.hpp"
#include "core/Layout.hpp"
#include "core/Replay.hpp"
#include "core/ReplayFormat.hpp"
#include "core/Safety.hpp"
#include "core/LevelText.hpp"
#include "core/StartPos.hpp"
#include "core/Stats.hpp"
#include "core/Version.hpp"
#include "installer/Steam.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <regex>
#include <set>
#include <tuple>

using namespace metro;

static int g_failed = 0, g_checks = 0;
#define CHECK(expr)                                                                      \
    do {                                                                                 \
        ++g_checks;                                                                      \
        if (!(expr)) {                                                                   \
            ++g_failed;                                                                  \
            std::cerr << __FILE__ << ":" << __LINE__ << ": failed: " #expr "\n";         \
        }                                                                                \
    } while (0)

static Registry fresh() {
    Registry r;
    registerCatalog(r);
    return r;
}

static double number(Option const& o) {
    return o.type == OptionType::Int ? o.asInt() : std::get<double>(o.value);
}

static void options() {
    auto r = fresh();
    auto& speed = r.get("speedhack.speed").option("speed");
    CHECK(speed.set(999.0) && speed.asFloat() == 10.f);
    CHECK(speed.set(-1.0) && std::abs(speed.asFloat() - 0.05f) < 1e-6f);
    CHECK(speed.set(2) && speed.asFloat() == 2.f); // JSON may hand us an int
    CHECK(!speed.set(std::string("fast")) && speed.asFloat() == 2.f);
    CHECK(!speed.set(std::numeric_limits<double>::quiet_NaN()));
    auto& corner = r.get("status.display").option("corner");
    CHECK(corner.set(99) && corner.asInt() == 3);
    auto& accent = r.get("general.interface").option("accent");
    CHECK(accent.set(Color{5, -1, .5f, 1}) && accent.asColor() == (Color{1, 0, .5f, 1}));
    accent.reset();
    CHECK(accent.value == accent.fallback);

    // The mouse wheel: steps that fit the range, along round values.
    auto step = [&](char const* id, char const* name) { return r.get(id).option(name).step(); };
    auto is = [](double got, double want) { return std::abs(got - want) < 1e-9; };
    CHECK(is(step("level.hitboxes", "width"), 0.05) && is(step("speedhack.speed", "speed"), 0.1));
    CHECK(is(step("display.fps", "limit"), 10) && is(step("level.auto_deafen", "percent"), 1));
    CHECK(is(step("status.display", "opacity"), 0.01) && is(step("level.random_seed", "seed"), 10000));
    auto& width = r.get("level.hitboxes").option("width");
    CHECK(width.scroll(1) && is(std::get<double>(width.value), 1.3) && width.scroll(-1) && is(std::get<double>(width.value), 1.25));
    width.set(1.27); // off the round values: up and down go to the nearest one
    CHECK(width.scroll(1) && is(std::get<double>(width.value), 1.3));
    width.set(1.27);
    CHECK(width.scroll(-1) && is(std::get<double>(width.value), 1.25) && width.scroll(3) && is(std::get<double>(width.value), 1.4));
    CHECK(width.scroll(1000) && width.asFloat() == 4.f && !width.scroll(1) && width.scroll(-1) && is(std::get<double>(width.value), 3.95));
    auto& fps = r.get("display.fps").option("limit");
    CHECK(fps.scroll(1) && fps.asInt() == 250 && !fps.scroll(0));
    CHECK(!accent.scroll(1) && !corner.scroll(1));
    for (auto& f : r.all()) for (auto& o : f.options) { // from one end to the other, and back
        if (o.type != OptionType::Int && o.type != OptionType::Float) continue;
        CHECK(o.step() > 0 && (o.type == OptionType::Float || o.step() == std::floor(o.step())));
        int up = 0, down = 0;
        o.set(o.min);
        while (o.scroll(1) && ++up < 1000) {}
        CHECK(number(o) == o.max && up <= 160);
        while (o.scroll(-1) && ++down < 1000) {}
        CHECK(number(o) == o.min && down <= 160);
    }
    Option open{"x", "X", OptionType::Float, 0.0, 0.0, 0, 0, {}}, count{"y", "Y", OptionType::Int, 0, 0, 0, 0, {}};
    CHECK(is(open.step(), 0.1) && count.step() == 1 && open.scroll(-3) && is(number(open), -0.3) && count.scroll(7) && count.asInt() == 7);
}

static void lookup() {
    auto r = fresh();
    CHECK(r.search("NOCLIP").front()->id == "level.noclip");
    CHECK(r.search("speedhack audio").size() == 1);
    CHECK(r.search("zzzz").empty());
    bool threw = false;
    try { r.get("nope"); } catch (std::out_of_range const&) { threw = true; }
    CHECK(threw);
    threw = false;
    Feature duplicate;
    duplicate.id = "level.noclip";
    try { r.add(duplicate); } catch (std::invalid_argument const&) { threw = true; }
    CHECK(threw);
}

static void catalog() {
    auto r = fresh();
    CHECK(!r.anyCheatActive()); // a new install must be clean
    std::set<int> keys;
    for (auto& f : r.all()) {
        CHECK(!f.name.empty() && !f.description.empty());
        auto const french = frenchDescription(f.id);
        CHECK(!french.empty() && french != f.description);
        if (f.key) CHECK(keys.insert(f.key).second); // no two defaults share a key
        std::set<std::string> ids;
        for (auto& o : f.options) {
            CHECK(ids.insert(o.id).second);
            auto copy = o;
            CHECK(copy.set(o.fallback) && copy.value == o.fallback); // default is in range
        }
    }
}

// Every hack has a place in the menu, and every place in the menu leads somewhere.
static void menu() {
    auto r = fresh();
    std::set<std::string> reached, tabs, missing;
    auto reach = [&](std::string const& ref) {
        auto const slash = ref.find('/');
        auto* f = r.find(ref.substr(0, slash));
        CHECK(f);
        if (!f) { std::cerr << "no such feature: " << ref << "\n"; return; }
        if (slash != std::string::npos) { f->option(ref.substr(slash + 1)); reached.insert(ref); return; }
        reached.insert(ref);
        for (auto& o : f->options) reached.insert(ref + "/" + o.id); // in its popup, or in a place of its own
    };
    std::vector<int> rowsInColumn(9);
    for (auto const& tab : menuLayout()) {
        CHECK(tabs.insert(tab.name).second && !tab.rows.empty() && tab.column >= 0 && tab.column < 9);
        if (!tab.scrolls) rowsInColumn[size_t(tab.column)] += int(tab.rows.size()) + 1;
        for (auto const& row : tab.rows) {
            CHECK(!row.cells.empty() && row.cells.size() <= 2);
            for (auto const& cell : row.cells) {
                if (!cell.ref.empty()) reach(cell.ref);
                for (auto const& ref : cell.more) reach(ref);
                if (cell.kind == Cell::Kind::Missing) CHECK(inFrench(cell.note) != cell.note && !cell.note.empty() && missing.insert(tab.name + cell.label).second);
                if (cell.kind == Cell::Kind::Group) CHECK(!cell.label.empty() && !cell.more.empty());
            }
        }
    }
    CHECK(tabs.size() == 15);
    for (int rows : rowsInColumn) CHECK(rows <= 30); // else the menu would have to shrink
    for (auto& f : r.all()) {
        if (f.kind != Kind::Panel && !reached.contains(f.id)) { ++g_failed; std::cerr << "not in the menu: " << f.id << "\n"; }
        for (auto& o : f.options) {
            if (!reached.contains(f.id + "/" + o.id)) { ++g_failed; std::cerr << "not in the menu: " << f.id << "/" << o.id << "\n"; }
        }
    }
}

static void backrooms() {
    std::vector<uint8_t> picture;
    for (uint32_t seed = 0; seed < 300; ++seed) {
        Backrooms rooms(seed);
        auto const& way = rooms.wayOut();
        CHECK(!rooms.isWall(1, 1) && rooms.isWall(rooms.exit().x, rooms.exit().z) && way.size() > 18);
        // Walk it for real: turn to the next square, go there.
        auto spots = way;
        spots.push_back(rooms.exit());
        for (auto const& to : spots) {
            for (int i = 0; i < 2000 && !rooms.escaped(); ++i) {
                float const dx = float(to.x) + 0.5f - rooms.x, dz = float(to.z) + 0.5f - rooms.z;
                if (std::hypot(dx, dz) < 0.1f) break;
                float const turn = std::remainder(std::atan2(dz, dx) - rooms.angle, 6.2831853f);
                rooms.update(1.f / 60, {std::abs(turn) < 0.1f, false, turn < -0.02f, turn > 0.02f});
                CHECK(!rooms.isWall(int(std::floor(rooms.x)), int(std::floor(rooms.z))));
            }
        }
        CHECK(rooms.escaped());
        if (seed < 20) {
            rooms.render(picture);
            CHECK(picture.size() == size_t(Backrooms::Width) * Backrooms::Height * 4);
        }
    }
    Backrooms still(5);
    float const before = still.x + still.z;
    still.update(1, {});
    CHECK(!still.escaped() && still.x + still.z == before);
}

static void safety() {
    auto r = fresh();
    auto& noclip = r.get("level.noclip");
    noclip.enabled = true;
    CHECK(r.anyCheatActive());
    applyPolicy(r, false, Ruleset::Competitive);
    CHECK(!noclip.active() && noclip.enabled && !r.anyCheatActive());
    CHECK(r.get("level.complete").blocked);
    CHECK(!r.get("status.fps").blocked);
    applyPolicy(r, false, Ruleset::Off);
    CHECK(noclip.active());
    applyPolicy(r, true, Ruleset::Off);
    CHECK(!noclip.active());

    SafetyTracker t;
    t.beginAttempt(false, false);
    CHECK(!t.blocksProgress(false, true));
    t.observe(true);
    t.observe(false); // switched off again mid-attempt
    CHECK(t.tainted() && t.blocksProgress(false, true));
    CHECK(!t.blocksProgress(false, false));
    t.beginAttempt(false, true); // practice respawn keeps the taint
    CHECK(t.tainted());
    t.beginAttempt(false, false);
    CHECK(!t.tainted());
    CHECK(t.blocksProgress(true, false));
}

static void stats() {
    CpsCounter cps;
    for (double at : {0.0, 0.1, 0.2, 0.9}) cps.click(at);
    CHECK(cps.current(0.95) == 4);
    CHECK(cps.current(1.0) == 3);
    CHECK(cps.current(5.0) == 0);
    CHECK(cps.best() == 4 && cps.total() == 4);

    NoclipStats n;
    CHECK(n.accuracy() == 100.0);
    for (int frame = 0; frame < 10; ++frame) {
        if (frame == 2 || frame == 3 || frame == 7) { n.markHit(); n.markHit(); }
        n.endFrame();
    }
    CHECK(std::abs(n.accuracy() - 70.0) < 1e-9);
    CHECK(n.deaths() == 2);
    CHECK(!n.exceeds(0, 0) && n.exceeds(80, 0) && !n.exceeds(60, 0) && n.exceeds(0, 2) && !n.exceeds(0, 3));

    CHECK(formatDuration(65.25) == "1:05.250");
    CHECK(formatDuration(3723) == "1:02:03.000");
    CHECK(formatDuration(59.9996) == "1:00.000");
    CHECK(formatDuration(-1) == "0:00.000");
    CHECK(formatPercent(99.999, 2) == "99.99%");
    CHECK(formatPercent(100, 2) == "100.00%");
    CHECK(formatPercent(0.29, 2) == "0.29%");
    CHECK(formatPercent(42.9, 0) == "42%");
    CHECK(formatClock(0, 5, 9, true) == "12:05:09 AM");
    CHECK(formatClock(13, 5, 9, true) == "1:05:09 PM");
    CHECK(formatClock(13, 5, 9, false) == "13:05:09");
    CHECK(approach(0, 1, 0.1f, 0.2f) == 0.5f);
    CHECK(approach(0, 1, 5, 0.2f) == 1);
    CHECK(approach(1, 0, 0.1f, 0) == 0);
}

static void layout() {
    TabLayout l;
    for (auto [id, column, height] : {std::tuple{"a", 0, 100.f}, {"b", 0, 50.f}, {"c", 1, 300.f}}) {
        TabWindow tab;
        tab.id = id, tab.column = column, tab.height = tab.fullHeight = height;
        l.tabs.push_back(tab);
    }
    l.arrange(200, 4);
    CHECK(l.tabs[0].x == 4 && l.tabs[0].y == 4);
    CHECK(l.tabs[1].x == 4 && l.tabs[1].y == 108); // stacked under a
    CHECK(l.tabs[2].x == 208 && l.tabs[2].y == 4);
    CHECK(l.width(200, 4) == 412 && l.height(4) == 308);
    l.tabs[2].scrolls = true;
    CHECK(l.height(4) == 162); // a scrolling tab takes what is left
    l.tabs[2].scrolls = false;
    l.tabs[0].height = 20; // collapsed: b closes the gap
    l.arrange(200, 4);
    CHECK(l.tabs[1].y == 28);
    l.tabs[0].moved = true, l.tabs[0].x = 700, l.tabs[0].y = 500;
    l.arrange(200, 4);
    CHECK(l.tabs[0].x == 700 && l.tabs[1].y == 4); // a stays put, b takes its place
    CHECK(l.height(4) == 308);                     // collapsing or dragging does not resize the menu
    l.reset();
    l.arrange(200, 4);
    CHECK(l.tabs[0].x == 4 && l.tabs[1].y == 28);
}

static void iconLooks() {
    using namespace looks;
    std::set<int> colours;
    std::set<std::pair<int, int>> places;
    for (auto const& s : swatches()) {
        colours.insert(s.index), places.insert({s.column, s.row});
        CHECK(s.column >= 0 && s.column < 16 && s.row >= 0 && s.row < 8);
    }
    CHECK(swatches().size() == 107 && colours.size() == 107 && places.size() == 107); // every colour once
    CHECK(*colours.begin() == 0 && *colours.rbegin() == 106);

    CHECK((fromHue(0) == Rgb{255, 0, 0}) && (fromHue(1.0 / 3) == Rgb{0, 255, 0}) && (fromHue(2.0 / 3) == Rgb{0, 0, 255}));
    CHECK((fromHue(1) == Rgb{255, 0, 0}) && (fromHue(-1.0 / 3) == Rgb{0, 0, 255}) && (fromHue(0.2, 0) == Rgb{}));
    Paint p;
    CHECK(!p.moves());
    p.kind = Paint::Kind::Rainbow, p.seconds = 3;
    CHECK(p.moves() && shade(p, 0) == (Rgb{255, 0, 0}) && shade(p, 1) == (Rgb{0, 255, 0}) && shade(p, 3) == shade(p, 0));
    p.seconds = 0; // a broken file must not divide by zero
    CHECK(shade(p, 0.25) == (Rgb{0, 255, 255}));
    p.colors = {Rgb{0, 0, 0}, Rgb{200, 100, 50}, Rgb{0, 0, 200}};
    p.kind = Paint::Kind::Fade2, p.seconds = 4;
    CHECK(shade(p, 0) == p.colors[0] && shade(p, 1) == (Rgb{100, 50, 25}) && shade(p, 2) == p.colors[1]);
    CHECK(shade(p, 3) == shade(p, 1)); // and back again
    p.kind = Paint::Kind::Fade3, p.seconds = 6;
    CHECK(shade(p, 2) == p.colors[1] && shade(p, 4) == p.colors[2] && shade(p, 5) == (Rgb{0, 0, 100}));
    p.kind = Paint::Kind::Custom;
    CHECK(!p.moves() && shade(p, 9) == p.colors[0]);

    Looks l;
    l.players[0].trail = 1, l.players[1].trail = 2;
    CHECK(l.of(0).trail == 1 && l.of(1).trail == 1 && l.swaps(1) && !l.swaps(0));
    l.swapped = false;
    CHECK(!l.swaps(1));
    l.linked = false, l.swapped = true;
    CHECK(l.of(1).trail == 2 && !l.swaps(1));
}

static void replay() {
    Replay r;
    r.level = "Stereo Madness\nx";
    r.levelID = 1;
    r.seed = 18446744073709551615ull;
    HeldButtons none{}, jump{};
    jump[0][1] = true;
    r.add({10, 1, true, false});
    r.add({20, 1, false, false});
    r.add({20, 3, true, true});
    r.add({30, 1, true, false});

    auto copy = Replay::parse(r.serialize());
    CHECK(copy && copy->inputs() == r.inputs() && copy->seed == r.seed && copy->levelID == 1);
    CHECK(copy && copy->level == "Stereo Madness x");
    CHECK(!Replay::parse("") && !Replay::parse("something else"));
    CHECK(!Replay::parse("metrohack-replay 1\nlevel 1 a\nseed 1\n5 9 1 0\n"));           // no such button
    CHECK(!Replay::parse("metrohack-replay 1\nlevel 1 a\nseed 1\n5 1 1 0\n4 1 0 0\n")); // out of order
    CHECK(Replay::parse("metrohack-replay 1\r\nlevel 1 a b\r\nseed 1\r\n5 1 1 0\r\n")->level == "a b");

    CHECK(!r.next(9));
    CHECK(r.next(10)->step == 10 && !r.next(19)); // each once
    CHECK(r.next(25)->button == 1 && r.next(25)->button == 3 && !r.next(25));
    CHECK(r.next(99) && r.finished() && !r.next(99));

    CHECK(r.seek(15) == jump && r.next(20)->step == 20);
    CHECK(r.seek(10) == none && r.next(10)->step == 10); // an input on that very step is still to come

    r.cut(15, none); // respawned with the button let go: it must be released
    CHECK(r.inputs().size() == 2 && r.inputs()[1] == (ReplayInput{15, 1, false, false}));
    r.cut(12, jump); // still holding: nothing to fix
    CHECK(r.inputs().size() == 1);
    r.cut(0, jump); // fresh attempt while holding
    CHECK(r.inputs().size() == 1 && r.inputs()[0] == (ReplayInput{0, 1, true, false}));
    r.clear();
    CHECK(r.empty() && r.finished());

    CHECK(safeFileName("my run 1") == "my run 1");
    CHECK(safeFileName("../../evil") == "_.._evil" && safeFileName("a/b:c?") == "a_b_c_");
    CHECK(safeFileName("") == "replay" && safeFileName(" .. ") == "replay" && safeFileName("x. ") == "x");
    CHECK(safeFileName(std::string(79, 'a') + "\u00e9") == std::string(79, 'a')); // never half a character
}

// Typos in ids would only show up in-game, so compare src/ against the catalog.
static void sourceMatchesCatalog() {
    namespace fs = std::filesystem;
    auto r = fresh();
    std::regex const featureRef(R"rx((?:feature|onAction)\(\s*"([^"]+)")rx");
    std::regex const optionRef(R"rx(option\(\s*"([^"]+)"\s*,\s*"([^"]+)"\s*\))rx");
    std::set<std::string> features, opts;
    for (auto& entry : fs::recursive_directory_iterator(fs::path(METRO_SOURCE_DIR) / "src")) {
        if (!entry.is_regular_file()) continue;
        std::ifstream in(entry.path());
        std::string const code{std::istreambuf_iterator<char>(in), {}};
        for (std::sregex_iterator it(code.begin(), code.end(), featureRef), end; it != end; ++it) features.insert((*it)[1]);
        for (std::sregex_iterator it(code.begin(), code.end(), optionRef), end; it != end; ++it)
            opts.insert((*it)[1].str() + "/" + (*it)[2].str());
    }
    std::set<std::string> knownFeatures, knownOptions;
    for (auto& f : r.all()) {
        knownFeatures.insert(f.id);
        for (auto& o : f.options) knownOptions.insert(f.id + "/" + o.id);
        if (f.kind != Kind::Panel && !features.contains(f.id)) {
            ++g_failed;
            std::cerr << "in the menu but never used in src/: " << f.id << "\n";
        }
    }
    for (auto& id : features) if (!knownFeatures.contains(id)) { ++g_failed; std::cerr << "unknown feature in src/: " << id << "\n"; }
    for (auto& id : opts) if (!knownOptions.contains(id)) { ++g_failed; std::cerr << "unknown option in src/: " << id << "\n"; }
    for (auto& id : knownOptions) if (!opts.contains(id)) { ++g_failed; std::cerr << "option never used in src/: " << id << "\n"; }
    g_checks += int(features.size() + opts.size());
}

static void levelText() {
    CHECK(withExactPosition("1,1,2,12345.7,3,45,21,4;", 12345.678f, 45) == "1,1,2,12345.678,3,45,21,4;");
    CHECK(withExactPosition("1,8,2,-0.5,3,15;", -0.5f, 15.0001f) == "1,8,2,-0.5,3,15.0001;");
    CHECK(withExactPosition("1,8,2,1,3,2", 0.00001f, 2) == "1,8,2,0.00001,3,2");
    CHECK(withExactPosition("1,8,3,1,2,2;", 9, 9) == "1,8,3,1,2,2;");
    CHECK(withExactPosition("", 9, 9).empty());
    CHECK(withExactPosition("1,8,2,1,3,2;", NAN, 9) == "1,8,2,1,3,2;");
}

static void startPos() {
    std::vector<Portal> const portals{{100, 13}, {200, 202}, {300, 11}, {400, 101}, {500, 286}, {600, 45},
                                      {700, 2926}, {800, 12}, {900, 287}};
    StartState const level{2, 1, false, false, false, false};
    CHECK(stateAt(level, portals, 50) == level);
    CHECK(stateAt(level, portals, 100) == level); // not touched yet
    CHECK((stateAt(level, portals, 650) == StartState{1, 2, true, true, true, true}));
    CHECK((stateAt(level, portals, 1000) == StartState{0, 2, true, false, false, true}));
    CHECK(stateAt(level, {}, 1000) == level);
    StartState s = level;
    CHECK(!applyPortal(s, 1) && s == level);
    StartState const chosen{4, 0, false, false, false, false}, played{2, 3, false, false, true, false};
    CHECK(bestState(chosen, &played, level, portals, 1000) == chosen); // set up by hand: left alone
    CHECK(bestState({}, &played, level, portals, 1000) == played);
    CHECK(bestState({}, nullptr, level, portals, 1000) == stateAt(level, portals, 1000));

    // The floor and ceiling belong around the portals the player came through.
    std::vector<Portal> const gates{{100, 13}, {200, 10}, {300, 286}, {400, 47}, {500, 287}};
    CHECK((centreAt({.mode = 1}, gates, 100) == Centre{}));
    CHECK((centreAt({.mode = 1}, gates, 250) == Centre{0, -1}));
    CHECK((centreAt({.mode = 4}, gates, 250) == Centre{})); // came some other way
    CHECK((centreAt({.mode = 1, .dual = true}, gates, 350) == Centre{0, 2}));
    CHECK((centreAt({.mode = 2, .dual = true}, gates, 450) == Centre{3, 2}));
    CHECK((centreAt({.mode = 2, .dual = true}, gates, 600) == Centre{3, -1}));
    CHECK((centreAt({}, {}, 600) == Centre{}));
}

static void replayFormats() {
    Replay r;
    r.level = "Caf\u00e9 \"\\ 1";
    r.levelID = 128;
    r.seed = 3000000000; // too big for the bots that read a signed number
    r.rate = 480;
    for (std::uint64_t i = 0; i < 400; ++i) r.add({i * 700 * 32 + (i % 3 ? 0 : 5), int(i % 3) + 1, i % 2 == 0, i % 5 == 0});
    for (auto format : {ReplayFormat::MetroHack, ReplayFormat::GdrJson, ReplayFormat::Gdr}) {
        for (int first : {0, 1}) {
            auto const bytes = writeReplay(r, format, first);
            auto const back = readReplay(bytes, 1 - first); // our files say how they count
            CHECK(back && back->inputs() == r.inputs());
            CHECK(back && back->level == r.level && back->levelID == 128 && back->seed == r.seed && back->rate == 480);
            // Cut-off and damaged files must fail or load, never crash.
            if (format != ReplayFormat::MetroHack) {
                bool cut = false;
                for (size_t n = 0; n < bytes.size(); n += 1 + n / 200) cut |= readReplay(bytes.substr(0, n), 0).has_value();
                CHECK(!cut);
            }
            std::uint32_t random = 1;
            for (int i = 0; i < 1500; ++i) {
                auto broken = bytes.substr(0, 3000);
                for (int k = 0; k < 3; ++k) {
                    random = random * 1664525 + 1013904223;
                    broken[(random >> 8) % broken.size()] = char(random >> 24);
                }
                (void)readReplay(broken, 0);
            }
        }
    }
    CHECK(!readReplay("", 0) && !readReplay("{}", 0) && !readReplay("{\"inputs\":3}", 0) && !readReplay("\xdf\xff\xff\xff\xff", 0));
    CHECK(!readReplay(std::string(100000, '['), 0) && !readReplay("{\"a\":" + std::string(100000, '['), 0));
    CHECK(!readReplay(std::string(100000, '\x91'), 0));

    // What another bot writes: other order, unknown names, no frame rate, frames from 1.
    auto const json = readReplay(R"( {"author":"a","bot":{"name":"b","version":"1"},"coins":0,"extra":[1,{"x":null}],
        "inputs":[{"2p":false,"btn":1,"down":true,"frame":1},{"2p":true,"btn":3,"down":false,"frame":25,"y":1.5e2}],
        "level":{"id":5,"name":"\u00e9\ud83d\ude00"},"seed":7,"version":1.0} )", 1);
    CHECK(json && json->rate == 240 && json->seed == 7 && json->levelID == 5 && json->level == "\u00e9\U0001F600");
    CHECK(json && json->inputs() == (std::vector<ReplayInput>{{0, 1, true, false}, {24 * 32, 3, false, true}}));
    // A low frame rate from an older game keeps its timing.
    auto const old = readReplay(R"({"framerate":60,"inputs":[{"2p":false,"btn":1,"down":true,"frame":30}]})", 0);
    CHECK(old && old->rate == 240 && old->inputs()[0].step == 120 * 32);
    CHECK(!readReplay(R"({"inputs":[{"2p":false,"btn":9,"down":true,"frame":30}]})", 0));

    // GDR version 2, byte by byte.
    auto gdr2 = [](bool platformer, bool additions, std::string const& inputs) {
        std::string s = "GDR";
        s += '\x02';                                    // version
        s += additions ? std::string("\x04Phys") : std::string(1, '\0');
        s += std::string("\x02me\0", 4);                // author, description
        s += std::string("\x40\0\0\0", 4);              // duration
        s += "\xBA\xAC\x01";                            // game version
        s += std::string("\x40\x6E\0\0\0\0\0\0", 8);  // 240.0
        s += std::string("\x09\0\0", 3);                // seed, coins, low detail
        s += char(platformer);
        s += std::string("\x01" "b\x01", 3);            // bot
        s += std::string("\x80\x01\x01" "L", 4);        // level 128, "L"
        s += std::string("\0\x02\x05\x06", 4);          // additions, two deaths
        return s + inputs;
    };
    // Player 1 presses on 2 and lets go on 102, player 2 presses on 50.
    auto const two = readReplay(gdr2(false, false, "\x03\x02\x05\xC8\x01\x65"), 0);
    CHECK(two && two->levelID == 128 && two->level == "L" && two->seed == 9 && two->rate == 240);
    CHECK(two && two->inputs() == (std::vector<ReplayInput>{{2 * 32, 1, true, false}, {50 * 32, 1, true, true}, {102 * 32, 1, false, false}}));
    auto const walk = readReplay(gdr2(true, true, "\x01\x01\x1F\x02zz"), 0); // right, on frame 3, two extra bytes
    CHECK(walk && walk->inputs() == (std::vector<ReplayInput>{{3 * 32, 3, true, false}}));
    CHECK(!readReplay(gdr2(true, true, "\x01\x01\x1F\x05zz"), 0));

    CHECK(Replay::parse("metrohack-replay 1\nlevel 1 a\nseed 1\n5 1 1 0\n")->rate == 240);
    CHECK(Replay::parse("metrohack-replay 1\nlevel 1 a\nseed 1\nrate 480\n5 1 1 0\n")->rate == 480);
}

void frameLock() {
    FrameLock lock;
    CHECK(lock.next(0.05f, 0.01f, false) == 0.01f);
    CHECK(lock.next(0.005f, 0.01f, false) == 0.005f);
    // Real Time: one slow frame is caught up with, and nothing is counted twice.
    float clock = 0.1f, game = lock.next(0.1f, 0.02f, true);
    CHECK(game == 0.02f);
    for (int i = 0; i < 400; ++i) {
        float const step = lock.next(0.005f, 0.02f, true);
        CHECK(step <= 0.05f);
        clock += 0.005f;
        game += step;
    }
    CHECK(std::abs(clock - game) < 0.001f);
    // Every frame slower than the limit: still the right speed in the end.
    clock = game = 0;
    for (int i = 0; i < 400; ++i) game += lock.next(0.04f, 0.01f, true), clock += 0.04f;
    CHECK(std::abs(clock - game) < 0.2f);
    CHECK(lock.next(0.005f, 0.01f, false) == 0.005f); // switched off: the debt is dropped
}

void unavailable() {
    Feature f;
    f.enabled = true;
    CHECK(f.active());
    f.missing = "Needs a mod that is not installed.";
    CHECK(!f.active());
}

void scatter() {
    CHECK(easeInOut(0) == 0 && easeInOut(1) == 1 && easeInOut(0.5f) == 0.5f);
    CHECK(easeInOut(-1) == 0 && easeInOut(2) == 1);
    for (int i = 0; i < 100; ++i) {
        CHECK(easeInOut(float(i) / 100) < easeInOut(float(i + 1) / 100));
        // Wherever a tab waits, none of it is on the screen.
        for (int side = 0; side < 4; ++side) {
            auto const at = outside(side, float(i) / 99, 200, 700, 1920, 1080);
            CHECK(at.x + 200 <= 0 || at.x >= 1920 || at.y + 700 <= 0 || at.y >= 1080);
            CHECK(at.x >= -200 && at.x <= 1920 && at.y >= -700 && at.y <= 1080);
        }
    }
}

/// The installer finds the game by reading Steam's files.
static void steamFiles() {
    using namespace metro::steam;
    std::string const folders = R"("libraryfolders"
{
	"0"
	{
		"path"		"C:\\Program Files (x86)\\Steam"
		"label"		""
		"apps"
		{
			"322170"		"336130896"
		}
	}
	"1"
	{
		"path"		"D:\\Jeux d'été"
		"label"		"path"
	}
})";
    CHECK((libraries(folders) == std::vector<std::string>{"C:\\Program Files (x86)\\Steam", "D:\\Jeux d'été"}));
    CHECK(installFolder("\"AppState\" { \"appid\" \"322170\" \"installdir\" \"Geometry Dash\" }") == "Geometry Dash");
    // Never a folder outside Steam's own, and nothing from an empty or damaged file.
    for (char const* bad : {"", "\"installdir\"", "\"installdir\" \"Geometry Da", "\"installdir\" \"\"", "\"installdir\" \"..\"",
                            "\"installdir\" \"..\\\\Windows\"", "\"installdir\" \"C:x\"", "\"installdir\" { \"a\" \"b\" }"})
        CHECK(installFolder(bad).empty());
    for (size_t cut = 0; cut < folders.size(); ++cut) CHECK(libraries(folders.substr(0, cut)).size() <= 2);
}

static void versions() {
    for (auto [offered, current, newer] : {std::tuple{"0.1.1", "0.1.0", true}, {"v0.2.0", "0.1.9", true}, {"1.0.0", "v0.99.99", true}, {"0.10.0", "0.9.0", true},
                                           {"0.1.0", "0.1.0", false}, {"0.1.0", "0.2.0", false}, {"", "0.1.0", false}, {"2", "0.1.0", false},
                                           {"9.9.9-beta", "0.1.0", false}, {"9.9.9.9", "0.1.0", false}, {"9..9", "0.1.0", false}, {"99999999999.0.0", "0.1.0", false}})
        CHECK(isNewer(offered, current) == newer);
}

int main() {
    versions();
    steamFiles();
    frameLock();
    unavailable();
    scatter();
    replayFormats();
    levelText();
    startPos();
    options();
    lookup();
    catalog();
    menu();
    backrooms();
    safety();
    stats();
    layout();
    iconLooks();
    replay();
    sourceMatchesCatalog();
    std::cout << g_checks << " checks, " << g_failed << " failed\n";
    return g_failed ? 1 : 0;
}
