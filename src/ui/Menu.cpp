#include "App.hpp"
#include "core/French.hpp"
#include "core/MenuLayout.hpp"
#include "core/Scatter.hpp"
#include "ui/Theme.hpp"
#include "ui/Ui.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <imgui.h>
#include <imgui_internal.h>
#include <iterator>
#include <misc/cpp/imgui_stdlib.h>
#include <random>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace metro {

TabLayout defaultLayout() {
    TabLayout layout;
    for (auto const& tab : menuLayout()) {
        TabWindow window;
        window.id = tab.name;
        window.column = tab.column;
        window.scrolls = tab.scrolls;
        layout.tabs.push_back(std::move(window));
    }
    return layout;
}

namespace ui {

namespace {

constexpr double WheelHold = 0.6; ///< seconds the mouse wheel stays with what it was turning

ImFont* g_regular = nullptr;
ImFont* g_bold = nullptr;

struct MenuState {
    float openness = 0; ///< 0 closed, 1 open
    bool wasOpen = false;
    struct Origin {
        int side;
        float along;
    };
    std::unordered_map<std::string, Origin> origins; ///< where each tab flies in from or out to, new every time
    float scale = 1;
    std::string query;
    std::unordered_set<Feature*> matches; ///< of the query
    bool pickingForKey = false;           ///< "Choose Hack to Set": the next hack clicked gets a key
    std::unordered_map<ImGuiID, float> popupHeights;
    std::unordered_map<ImGuiID, float> glow; ///< on/off animation per switch
    ImGuiID typingIn = 0;
    ImGuiID wheelOwner = 0;     ///< the number the mouse wheel is changing; 0: a list is scrolling
    double wheelUntil = 0;      ///< until then it stays that way, unless the mouse moves
    float wheelRest = 0;        ///< part of a notch, from touchpads
    bool wheelTaken = false;    ///< a number answered for the wheel in this frame
    float cellWidth = 0;        ///< of the cell being drawn; 0: the whole row
    bool focusSearch = false;   ///< the menu just opened
    bool typedSearch = false;   ///< someone started typing
    bool searchChanged = false; ///< scroll to the first match
} g_menu;

float px(float units) { return units * g_menu.scale; }

ImU32 accent(float alpha = 1.f) {
    static auto& option_ = option("general.interface", "accent");
    auto const c = option_.asColor();
    return ImGui::GetColorU32(ImVec4(c.r, c.g, c.b, c.a * alpha));
}

/// Colours for direct drawing. ImGui applies a row's greying only to its own widgets.
ImU32 faded(ImU32 color, float alpha = 1.f) { return ImGui::GetColorU32(color, alpha); }

float animationSeconds() {
    static auto& ms = option("general.interface", "animations");
    return ms.asInt() / 1000.f;
}

// --- rows ----------------------------------------------------------------------

struct Row {
    ImVec2 min, max;
    bool clicked = false, hovered = false, rightClicked = false;
};

float cellWidth() { return g_menu.cellWidth > 0 ? g_menu.cellWidth : ImGui::GetContentRegionAvail().x; }

/// Every cell in a tab or settings popup is one of these, all of the same height.
Row beginRow(char const* id) {
    Row row;
    row.min = ImGui::GetCursorScreenPos();
    ImVec2 const size(cellWidth(), px(theme::Row));
    row.max = {row.min.x + size.x, row.min.y + size.y};
    row.clicked = ImGui::InvisibleButton(id, size);
    row.hovered = ImGui::IsItemHovered();
    row.rightClicked = ImGui::IsItemClicked(ImGuiMouseButton_Right);
    if (row.hovered) ImGui::GetWindowDrawList()->AddRectFilled(row.min, row.max, faded(theme::RowHover));
    return row;
}

/// Full size, or smaller when the text would not fit the space.
float fittedSize(char const* text, float space) {
    float const size = px(theme::FontSize);
    float const width = g_regular->CalcTextSizeA(size, FLT_MAX, 0, text).x;
    return width > space ? size * space / width : size;
}

void rowText(Row const& row, char const* text, ImU32 color, bool centered = false, float right = 18) {
    float const inset = px(theme::Inset);
    float const space = row.max.x - row.min.x - inset - (centered ? inset : px(right)); // right side: bar or corner
    float const size = fittedSize(text, space);
    float x = row.min.x + inset;
    if (centered) x += (space - g_regular->CalcTextSizeA(size, FLT_MAX, 0, text).x) / 2;
    ImGui::GetWindowDrawList()->AddText(g_regular, size, {x, (row.min.y + row.max.y - size) / 2}, color, text);
}

bool onCorner(Row const& row) { return ImGui::GetIO().MousePos.x > row.max.x - px(26); }

/// Marks a button that opens a list.
void square(Row const& row) {
    float const x = row.max.x - px(8), y = (row.min.y + row.max.y) / 2, half = px(2.5f);
    ImGui::GetWindowDrawList()->AddRectFilled({x - half, y - half}, {x + half, y + half}, faded(theme::Off));
}

void swatch(Row const& row, Color c) {
    float const side = px(theme::Row - 6);
    ImVec2 const at(row.max.x - side - px(3), row.min.y + px(3));
    ImGui::GetWindowDrawList()->AddRectFilled(at, {at.x + side, at.y + side}, ImGui::GetColorU32(ImVec4(c.r, c.g, c.b, 1)));
}

void corner(Row const& row, ImU32 color) {
    float const size = px(12), inset = px(4);
    ImVec2 const at(row.max.x - inset, row.max.y - inset);
    ImGui::GetWindowDrawList()->AddTriangleFilled({at.x, at.y - size}, at, {at.x - size, at.y}, color);
}

/// A switch: text turns accent-coloured and the bar on the right lights up.
Row toggleRow(char const* id, char const* label, bool on, bool hasMore, float alpha = 1.f, bool blocked = false,
              Color const* box = nullptr) {
    Row const row = beginRow(id);
    float& glow = g_menu.glow[ImGui::GetItemID()];
    glow = approach(glow, on ? 1.f : 0.f, ImGui::GetIO().DeltaTime, animationSeconds());
    auto* draw = ImGui::GetWindowDrawList();
    if (glow > 0) {
        ImU32 const strong = accent(0.22f * glow * alpha), none = accent(0);
        float const middle = (row.min.x + row.max.x) / 2;
        draw->AddRectFilledMultiColor({middle, row.min.y}, row.max, none, strong, strong, none);
    }
    rowText(row, label, on ? accent(alpha) : faded(blocked ? theme::Off : theme::Text, alpha), false,
            box ? 24 : hasMore ? 18 : 8);
    ImU32 const mark = on ? accent(alpha) : faded(theme::Off, alpha);
    if (box) swatch(row, *box);
    else if (hasMore) corner(row, mark);
    else draw->AddRectFilled({row.max.x - px(4), row.min.y + px(2)}, {row.max.x - px(1.5f), row.max.y - px(2)}, mark);
    return row;
}

void beginField() {
    // Dark boxes for typed or dragged values, slightly inset from the row.
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + px(2));
    ImGui::SetNextItemWidth(cellWidth() - px(4));
}

/// A number you drag, or double-click to type. ImGui centres the text of these, so
/// its own is hidden and drawn again on the left, except while typing.
template <class Drag>
bool numberField(std::string const& shown, ImU32 color, Drag drag) {
    beginField();
    ImGuiID const id = ImGui::GetID("##v");
    bool const typing = g_menu.typingIn == id;
    if (!typing) ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32_BLACK_TRANS);
    bool const changed = drag();
    if (!typing) ImGui::PopStyleColor();
    if (ImGui::IsItemActive() && ImGui::GetIO().WantTextInput) g_menu.typingIn = id;
    else if (typing) g_menu.typingIn = 0;
    if (!typing) {
        auto const min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
        float const size = fittedSize(shown.c_str(), max.x - min.x - px(6));
        ImGui::GetWindowDrawList()->AddText(g_regular, size, {min.x + px(3), (min.y + max.y - size) / 2}, color,
                                            shown.c_str());
    }
    return changed;
}

/// Notches turned on the number just drawn. A list that scrolls past under the mouse must not
/// change its numbers, nor a number give way to the next one, so who had the wheel keeps it.
int wheelNotches() {
    auto const& io = ImGui::GetIO();
    ImGuiID const id = ImGui::GetItemID();
    bool const held = ImGui::GetTime() < g_menu.wheelUntil;
    if (held ? g_menu.wheelOwner != id : !ImGui::IsItemHovered()) return 0;
    if (ImGui::IsItemActive()) return 0; // being dragged or typed in
    // Not ours yet: this notch has already moved the list, and brought the number here.
    bool const ready = ImGui::GetKeyOwner(ImGuiKey_MouseWheelY) == id;
    ImGui::SetKeyOwner(ImGuiKey_MouseWheelY, id); // the list around it stays where it is
    if (io.MouseWheel == 0 || !ready) return 0;
    if (g_menu.wheelOwner != id) g_menu.wheelRest = 0;
    g_menu.wheelOwner = id;
    g_menu.wheelUntil = ImGui::GetTime() + WheelHold;
    g_menu.wheelTaken = true;
    constexpr float Notch = 1.2f; // what the game's mouse code makes of one
    float const turned = io.MouseWheel / Notch;
    if (std::abs(turned) >= 0.5f) {
        g_menu.wheelRest = 0;
        return int(std::lround(turned));
    }
    g_menu.wheelRest += turned;
    int const whole = int(g_menu.wheelRest);
    g_menu.wheelRest -= float(whole);
    return whole;
}

std::string trimmed(double value) {
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%.2f", value);
    std::string out = buffer;
    while (out.back() == '0') out.pop_back();
    if (out.back() == '.') out.pop_back();
    return out;
}

/// "{} FPS" becomes "240 FPS"; a plain label becomes "Label: 240".
std::string labelled(Option const& o, std::string const& value) {
    auto text = o.label;
    if (auto const at = text.find("{}"); at != std::string::npos) return text.replace(at, 2, value);
    return text + ": " + value;
}

void keyRow(Feature& f, std::string const& label) {
    auto& app = App::get();
    bool const capturing = app.capturingKey == &f;
    ImGui::PushID(f.id.c_str());
    Row const row = beginRow("key");
    if (row.clicked) app.capturingKey = capturing ? nullptr : &f;
    auto const text = capturing ? std::string("Press a key (Esc clears)") : label + ": " + keyName(f.key);
    rowText(row, text.c_str(), capturing ? accent() : faded(f.key ? theme::Text : theme::TextMuted));
    ImGui::PopID();
}

/// `lit` shows the value in the accent colour, for values that are in use.
void optionRow(Option& o, bool lit = false) {
    ImU32 const textColor = lit ? accent() : faded(theme::Text);
    ImGui::PushID(&o);
    bool changed = false;
    switch (o.type) {
        case OptionType::Bool:
            if (toggleRow("bool", o.label.c_str(), o.asBool(), false).clicked) changed = o.set(!o.asBool());
            break;
        case OptionType::Int: {
            int v = o.asInt();
            float const speed = std::max(0.05f, float(o.max - o.min) / 400.f);
            changed = numberField(labelled(o, std::to_string(v)), textColor, [&] {
                return ImGui::DragInt("##v", &v, speed, int(o.min), int(o.max), "%d", ImGuiSliderFlags_AlwaysClamp);
            });
            if (changed) o.set(v);
            changed |= o.scroll(wheelNotches());
            break;
        }
        case OptionType::Float: {
            float v = o.asFloat();
            float const speed = float(o.max - o.min) / 600.f;
            changed = numberField(labelled(o, trimmed(v)), textColor, [&] {
                return ImGui::DragFloat("##v", &v, speed, float(o.min), float(o.max), "%.2f", ImGuiSliderFlags_AlwaysClamp);
            });
            if (changed) o.set(double(v));
            changed |= o.scroll(wheelNotches());
            break;
        }
        case OptionType::Text: {
            auto v = o.asText();
            beginField();
            if ((changed = ImGui::InputTextWithHint("##v", o.label.c_str(), &v))) o.set(v);
            break;
        }
        case OptionType::Choice: {
            // Each click moves to the next choice.
            Row const row = beginRow("choice");
            if (row.clicked) changed = o.set((o.asInt() + 1) % int(o.choices.size()));
            rowText(row, labelled(o, o.choices[size_t(o.asInt())]).c_str(), faded(theme::Text));
            break;
        }
        case OptionType::Color: {
            Row const row = beginRow("color");
            auto c = o.asColor();
            swatch(row, c);
            rowText(row, o.label.c_str(), faded(theme::Text));
            if (row.clicked) ImGui::OpenPopup("picker");
            if (ImGui::BeginPopup("picker")) {
                ImGui::SetNextItemWidth(px(200));
                if ((changed = ImGui::ColorPicker4("##c", &c.r, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_NoSidePreview)))
                    o.set(c);
                ImGui::EndPopup();
            }
            break;
        }
    }
    if (changed) App::get().settingsChanged();
    ImGui::PopID();
}

// --- language --------------------------------------------------------------------

/// Descriptions follow the computer's language unless one is chosen. Names stay in English.
bool french() {
    static auto& language = option("general.interface", "language");
    static bool const computer = computerSpeaksFrench();
    return language.asInt() == 0 ? computer : language.asInt() == 2;
}

std::string say(std::string const& english) { return french() ? std::string(inFrench(english)) : english; }

std::string describe(Feature const& f) {
    auto const text = french() ? frenchDescription(f.id) : std::string_view{};
    return text.empty() ? f.description : std::string(text);
}

// --- features --------------------------------------------------------------------

void tooltip(Feature const& f) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(8), px(6)));
    if (ImGui::BeginTooltip()) {
        ImGui::PushTextWrapPos(px(280));
        ImGui::TextUnformatted(describe(f).c_str());
        if (f.id.starts_with("safety.")) {
            auto& app = App::get();
            bool const cheating = registry().anyCheatActive() || app.safety.tainted();
            ImGui::TextDisabled("%s", say(!cheating                       ? "Right now: clean"
                                          : app.cheatedRunsAreBlocked() ? "Right now: cheating, not saving"
                                                                        : "Right now: cheating, saving on").c_str());
        }
        ImGui::PopTextWrapPos();
        if (f.blocked) ImGui::TextDisabled("%s", say("Blocked by your ruleset or Disable Cheats").c_str());
        if (f.key) ImGui::TextDisabled("%s", (say("Key: ") + keyName(f.key)).c_str());
        ImGui::EndTooltip();
    }
    ImGui::PopStyleVar();
}

bool contains(std::string text, std::string part) {
    for (auto* s : {&text, &part}) std::ranges::transform(*s, s->begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return text.find(part) != std::string::npos;
}

std::string owner(std::string const& ref) { return ref.substr(0, ref.find('/')); }
bool isOption(std::string const& ref) { return ref.find('/') != std::string::npos; }
Option& optionAt(std::string const& ref) { return registry().get(owner(ref)).option(ref.substr(ref.find('/') + 1)); }

/// Options with a place of their own are left out of their feature's popup.
bool hasOwnPlace(std::string const& ref) {
    static auto const placed = [] {
        std::unordered_set<std::string> refs;
        for (auto const& tab : menuLayout()) {
            for (auto const& row : tab.rows) {
                for (auto const& cell : row.cells) {
                    refs.insert(cell.ref);
                    refs.insert(cell.more.begin(), cell.more.end());
                }
            }
        }
        return refs;
    }();
    return placed.contains(ref);
}

/// Opens beside `row` when `open` is set. `draw` fills it with rows.
template <class Draw>
void popup(char const* id, Row const& row, bool open, Draw draw) {
    if (open) ImGui::OpenPopup(id);
    if (!ImGui::IsPopupOpen(id)) return;
    // Beside the tab, or on its left when there is no room. Kept fully on screen.
    ImVec2 const screen = ImGui::GetIO().DisplaySize;
    float const width = px(theme::PopupWidth), gap = px(theme::Gap);
    float& height = g_menu.popupHeights[ImGui::GetID(id)]; // as measured last frame
    float x = row.max.x + gap;
    if (x + width > screen.x) x = row.min.x - gap - width;
    ImGui::SetNextWindowPos({std::max(0.f, x), std::clamp(row.min.y, 0.f, std::max(0.f, screen.y - height - gap))});
    ImGui::SetNextWindowSizeConstraints({width, 0}, {width, screen.y});
    float const cell = std::exchange(g_menu.cellWidth, 0.f);
    if (ImGui::BeginPopup(id, ImGuiWindowFlags_NoMove)) {
        draw();
        height = ImGui::GetWindowHeight();
        ImGui::EndPopup();
    }
    g_menu.cellWidth = cell;
}

/// What a click on a hack does while a key is being assigned. False: nothing special.
bool usedForKey(Feature& f) {
    if (!g_menu.pickingForKey) return false;
    auto& app = App::get();
    g_menu.pickingForKey = false;
    if (app.chosenKey) app.bind(f, std::exchange(app.chosenKey, 0));
    else app.capturingKey = &f;
    return true;
}

void click(Feature& f) {
    if (!usedForKey(f) && !f.blocked) App::get().trigger(f);
}

/// A feature or option inside a popup, with its own settings in the open below it.
void popupEntry(std::string const& ref) {
    if (isOption(ref)) return optionRow(optionAt(ref));
    auto& f = registry().get(ref);
    ImGui::PushID(f.id.c_str());
    if (f.kind == Kind::Action && f.defaultKey) {
        keyRow(f, f.name);
    } else if (f.kind == Kind::Action) {
        Row const row = beginRow("action");
        rowText(row, f.name.c_str(), faded(theme::Text), true);
        if (row.clicked) click(f);
        if (row.hovered) tooltip(f);
    } else if (f.kind == Kind::Toggle) {
        Row const row = toggleRow("toggle", f.name.c_str(), f.active(), false, 1.f, f.blocked);
        if (row.clicked) click(f);
        if (row.hovered) tooltip(f);
    }
    for (auto& o : f.options) {
        if (f.kind == Kind::Panel || !hasOwnPlace(f.id + "/" + o.id)) optionRow(o);
    }
    ImGui::PopID();
}

void featureCell(Feature& f, Cell const& cell, float alpha) {
    ImGui::PushID(f.id.c_str());
    std::vector<Option*> options;
    for (auto& o : f.options) {
        if (!hasOwnPlace(f.id + "/" + o.id)) options.push_back(&o);
    }
    bool const hasMore = cell.corner || !options.empty() || !cell.more.empty();
    Row row;
    if (cell.centered || (f.kind == Kind::Action && !cell.leftAligned)) {
        row = beginRow("action");
        rowText(row, f.name.c_str(), f.active() ? accent(alpha) : faded(f.blocked ? theme::Off : theme::Text, alpha), true);
    } else {
        bool const colorOnly = options.size() == 1 && options[0]->type == OptionType::Color;
        row = toggleRow("toggle", f.name.c_str(), f.active(), hasMore, alpha, f.blocked, colorOnly ? &options[0]->asColor() : nullptr);
    }
    bool const more = row.rightClicked || (row.clicked && hasMore && onCorner(row));
    if (row.clicked && !more) click(f);
    if (row.hovered) tooltip(f);
    popup("settings", row, more, [&] {
        for (auto* o : options) optionRow(*o);
        for (auto const& ref : cell.more) popupEntry(ref);
        keyRow(f, "Key");
    });
    ImGui::PopID();
}

/// An option that has a place in a tab. Choices open a list; other kinds may have extra settings on the corner.
void optionCell(Cell const& cell) {
    auto& o = optionAt(cell.ref);
    auto& f = registry().get(owner(cell.ref));
    ImGui::PushID(cell.ref.c_str());
    if (o.type == OptionType::Choice) {
        Row const row = beginRow("choice");
        rowText(row, labelled(o, o.choices[size_t(o.asInt())]).c_str(), faded(theme::Text));
        corner(row, faded(theme::Off));
        if (row.hovered) tooltip(f);
        popup("choices", row, row.clicked || row.rightClicked, [&] {
            for (int i = 0; i < int(o.choices.size()); ++i) {
                ImGui::PushID(i);
                if (toggleRow("one", o.choices[size_t(i)].c_str(), o.asInt() == i, false).clicked) {
                    o.set(i);
                    App::get().settingsChanged();
                }
                ImGui::PopID();
            }
            for (auto const& ref : cell.more) popupEntry(ref);
        });
    } else if (cell.more.empty()) {
        optionRow(o);
    } else {
        ImVec2 const start = ImGui::GetCursorPos();
        float const width = cellWidth(), side = px(24);
        // A value with its own switch: changing it is asking for it.
        bool const switchable = std::ranges::find(cell.more, f.id) != cell.more.end();
        auto const before = o.value;
        g_menu.cellWidth = width - side;
        optionRow(o, switchable && f.active());
        if (switchable && !f.enabled && o.value != before) App::get().setEnabled(f, true);
        ImGui::SetCursorPos({start.x + width - side, start.y});
        g_menu.cellWidth = side;
        Row const row = beginRow("more");
        corner(row, switchable && f.active() ? accent() : faded(theme::Off));
        popup("settings", row, row.clicked || row.rightClicked, [&] {
            for (auto const& ref : cell.more) popupEntry(ref);
        });
        g_menu.cellWidth = 0;
    }
    ImGui::PopID();
}

void groupCell(Cell const& cell) {
    ImGui::PushID(cell.label.c_str());
    Row const row = beginRow("group");
    rowText(row, cell.label.c_str(), faded(theme::Text), cell.centered);
    if (!cell.centered) corner(row, faded(theme::Off));
    popup("settings", row, row.clicked || row.rightClicked, [&] {
        for (auto const& ref : cell.more) popupEntry(ref);
    });
    ImGui::PopID();
}

/// Greyed out in its place, with the reason under the mouse.
void missingCell(std::string const& label, std::string const& note, bool centered, float alpha) {
    Row const row = beginRow(label.c_str());
    rowText(row, label.c_str(), faded(theme::Off, 0.75f * alpha), centered, 6);
    if (!row.hovered) return;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(8), px(6)));
    if (ImGui::BeginTooltip()) {
        ImGui::PushTextWrapPos(px(280));
        ImGui::TextDisabled("%s", say(note).c_str());
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
    ImGui::PopStyleVar();
}

/// Typing starts a search, wherever the mouse is. The field needs two frames to
/// take the keyboard; what is typed until then waits here.
void typeToSearch() {
    static ImVector<ImWchar> waiting;
    static int ready = 0;
    auto& app = App::get();
    auto& io = ImGui::GetIO();
    auto& typed = io.InputQueueCharacters;
    if (!app.menuOpen() || app.capturingKey || app.choosingKey) {
        ready = 0;
        waiting.clear();
        return;
    }
    // The key that opened the menu or was just bound also arrives as a letter.
    if (++ready <= 3) return;
    if (io.WantTextInput) { // a field has the keyboard
        if (waiting.empty()) return;
        for (auto letter : typed) waiting.push_back(letter);
        typed.swap(waiting);
        waiting.clear();
        return;
    }
    for (auto letter : typed) {
        if (letter > ' ' || (letter == ' ' && !waiting.empty())) waiting.push_back(letter);
    }
    if (typed.empty() || waiting.empty()) return;
    typed.resize(0);
    g_menu.query.clear(); // a new search, not more of the last one
    g_menu.focusSearch = g_menu.typedSearch = true;
    for (auto& tab : app.layout.tabs) {
        if (tab.id == "MetroHack") tab.collapsed = false; // the field is in there
    }
}

void searchField() {
    beginField();
    static auto& autoSelect = option("general.interface", "auto_select");
    bool const typed = std::exchange(g_menu.typedSearch, false);
    if (std::exchange(g_menu.focusSearch, false) && (typed || autoSelect.asBool())) ImGui::SetKeyboardFocusHere();
    if (ImGui::InputTextWithHint("##search", "Search", &g_menu.query)) {
        auto const found = registry().search(g_menu.query);
        g_menu.matches = {found.begin(), found.end()};
        g_menu.searchChanged = true;
    }
    App::get().escapeCloses = ImGui::IsItemActive() && g_menu.query.empty();
}

/// Every hack with a key. The menu's own key is changed in Settings.
template <class Each>
void eachBound(Each each) {
    bool any = false;
    for (auto& f : registry().all()) {
        if (f.id == "general.menu" || f.kind == Kind::Panel || (!f.key && App::get().capturingKey != &f)) continue;
        any = true;
        each(f);
    }
    if (!any) rowText(beginRow("none"), "No keys set", faded(theme::TextMuted));
}

void keyWidget(Cell::Kind kind) {
    auto& app = App::get();
    if (kind == Cell::Kind::PickKey) {
        auto const at = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddRectFilled({at.x + px(2), at.y}, {at.x + cellWidth() - px(2), at.y + px(theme::Row)}, faded(theme::Field));
        Row const row = beginRow("key");
        auto const text = app.choosingKey ? std::string("Press a key...")
            : app.chosenKey               ? "Key: " + keyName(app.chosenKey) : std::string("Choose Keybind");
        rowText(row, text.c_str(), app.choosingKey ? accent() : faded(app.chosenKey ? theme::Text : theme::TextMuted));
        if (row.clicked) {
            app.choosingKey = !app.choosingKey;
            app.capturingKey = nullptr;
        }
    } else if (kind == Cell::Kind::PickHack) {
        if (app.capturingKey) g_menu.pickingForKey = false;
        bool const busy = app.capturingKey || g_menu.pickingForKey;
        auto const text = app.capturingKey ? "Press a key: " + app.capturingKey->name
            : g_menu.pickingForKey         ? std::string("Now click a hack...") : std::string("Choose Hack to Set");
        Row const row = beginRow("hack");
        rowText(row, text.c_str(), busy ? accent() : faded(theme::Text));
        square(row);
        if (row.clicked) {
            g_menu.pickingForKey = !busy;
            app.capturingKey = nullptr;
        }
    } else {
        bool const removing = kind == Cell::Kind::RemoveKeys;
        Row const row = beginRow(removing ? "remove" : "view");
        rowText(row, removing ? "Remove Keybinds" : "View Keybinds", faded(theme::Text));
        square(row);
        popup(removing ? "remove keys" : "keys", row, row.clicked, [&] {
            eachBound([&](Feature& f) {
                if (!removing) return keyRow(f, f.name);
                Row const one = beginRow(f.id.c_str());
                rowText(one, (f.name + ": " + keyName(f.key)).c_str(), faded(theme::Text));
                if (one.clicked) app.bind(f, 0);
            });
        });
    }
}

bool matchesQuery(Cell const& cell) {
    if (g_menu.query.empty()) return true;
    auto found = [](std::string const& ref) { return g_menu.matches.contains(registry().find(owner(ref))); };
    if (!cell.ref.empty()) return found(cell.ref);
    return contains(cell.label, g_menu.query) || std::ranges::any_of(cell.more, found);
}

void drawCell(Cell const& cell) {
    bool const widget = cell.ref.empty() && cell.label.empty();
    bool const matches = widget || matchesQuery(cell);
    float const alpha = matches ? 1.f : 0.25f;
    if (matches && !widget && !g_menu.query.empty() && g_menu.searchChanged && ImGui::GetScrollMaxY() > 0) {
        ImGui::SetScrollHereY(0.3f);
        g_menu.searchChanged = false; // the first match only, one tab at a time
    }
    if (cell.kind == Cell::Kind::Item && !isOption(cell.ref)) {
        auto& f = registry().get(cell.ref);
        if (!f.missing.empty()) return missingCell(f.name, f.missing, cell.centered, alpha);
        return featureCell(f, cell, alpha);
    }
    if (cell.kind == Cell::Kind::Missing) return missingCell(cell.label, cell.note, cell.centered, alpha);
    // The rest dims as a block.
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * alpha);
    switch (cell.kind) {
        case Cell::Kind::Item: optionCell(cell); break;
        case Cell::Kind::Group: groupCell(cell); break;
        case Cell::Kind::Search: searchField(); break;
        case Cell::Kind::Sort: {
            Row const row = beginRow("sort");
            rowText(row, "Sort Interface", faded(theme::Text), true);
            if (row.clicked) {
                App::get().layout.reset();
                App::get().layoutChanged();
            }
            break;
        }
        default: keyWidget(cell.kind); break;
    }
    ImGui::PopStyleVar();
}

void drawRows(MenuTab const& tab) {
    for (auto const& row : tab.rows) {
        ImVec2 const start = ImGui::GetCursorPos();
        float const width = ImGui::GetContentRegionAvail().x / float(row.cells.size());
        for (size_t i = 0; i < row.cells.size(); ++i) {
            ImGui::SetCursorPos({start.x + width * float(i), start.y});
            g_menu.cellWidth = width;
            drawCell(row.cells[i]);
        }
        g_menu.cellWidth = 0;
        ImGui::SetCursorPos({start.x, start.y + px(theme::Row)});
    }
    ImGui::Dummy({0, 0}); // tells ImGui about the last cursor move
}

// --- tabs ------------------------------------------------------------------------
/// Click the minus (or double-click) to collapse, drag anywhere to move.
void header(TabWindow& tab) {
    auto& app = App::get();
    ImVec2 const min = ImGui::GetCursorScreenPos();
    ImVec2 const size(ImGui::GetContentRegionAvail().x, px(theme::Row));
    ImVec2 const max(min.x + size.x, min.y + size.y);
    bool const clicked = ImGui::InvisibleButton("header", size);
    auto& io = ImGui::GetIO();
    bool const wasDrag = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0).x != 0 ||
        ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0).y != 0;
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
        tab.moved = true;
        // The header must stay reachable.
        tab.x = std::clamp(tab.x + io.MouseDelta.x / g_menu.scale, 0.f, io.DisplaySize.x / g_menu.scale - theme::TabWidth);
        tab.y = std::clamp(tab.y + io.MouseDelta.y / g_menu.scale, 0.f, io.DisplaySize.y / g_menu.scale - theme::Row);
        app.layoutChanged();
    }
    bool const onMinus = io.MousePos.x < min.x + px(28);
    if ((clicked && onMinus && !wasDrag) || (ImGui::IsItemHovered() && !onMinus && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))) {
        tab.collapsed = !tab.collapsed;
        app.layoutChanged();
    }

    auto* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(min, max, accent());
    float const middle = (min.y + max.y) / 2, half = px(1);
    ImU32 const white = faded(IM_COL32_WHITE);
    draw->AddRectFilled({min.x + px(6), middle - half}, {min.x + px(18), middle + half}, white);
    if (tab.collapsed) draw->AddRectFilled({min.x + px(12) - half, middle - px(6)}, {min.x + px(12) + half, middle + px(6)}, white);
    float const font = px(theme::TitleSize);
    float const width = g_bold->CalcTextSizeA(font, FLT_MAX, 0, tab.id.c_str()).x;
    draw->AddText(g_bold, font, {(min.x + max.x - width) / 2, middle - font / 2}, white, tab.id.c_str());
}

/// Each tab flies in from a spot outside the screen, and out to another.
void scatter() {
    static std::mt19937 random{std::random_device{}()};
    for (auto const& tab : App::get().layout.tabs)
        g_menu.origins[tab.id] = {std::uniform_int_distribution(0, 3)(random), std::uniform_real_distribution(0.f, 1.f)(random)};
}

void drawTab(TabWindow& tab, float arrived) {
    float const width = px(theme::TabWidth);
    ImVec2 at(px(tab.x), px(tab.y));
    if (arrived < 1) {
        auto const& screen = ImGui::GetIO().DisplaySize;
        auto const& origin = g_menu.origins[tab.id];
        float const height = px(tab.collapsed ? theme::Row : std::max(tab.height, tab.fullHeight));
        auto const from = outside(origin.side, origin.along, width, height, screen.x, screen.y);
        at = {std::lerp(from.x, at.x, arrived), std::lerp(from.y, at.y, arrived)};
    }
    ImGui::SetNextWindowPos(at);
    ImGui::SetNextWindowSizeConstraints({width, 0}, {width, FLT_MAX});
    auto flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoScrollWithMouse;
    if (!App::get().menuOpen()) flags |= ImGuiWindowFlags_NoInputs; // flying out
    ImGui::Begin(("metro-" + tab.id).c_str(), nullptr, flags);
    header(tab);
    auto const& rows = *std::ranges::find(menuLayout(), tab.id, &MenuTab::name);
    float const wanted = theme::Row * float(rows.rows.size());
    float const room = ImGui::GetIO().DisplaySize.y / g_menu.scale - tab.y - theme::Row - theme::Gap;
    if (tab.collapsed) {
    } else if (tab.scrolls && wanted > room) {
        ImGui::BeginChild("rows", {width, px(std::max(room, theme::Row * 3))});
        drawRows(rows);
        ImGui::EndChild();
    } else {
        drawRows(rows);
    }
    tab.height = theme::Row + (tab.collapsed ? 0 : std::min(wanted, tab.scrolls ? std::max(room, theme::Row * 3) : wanted));
    ImGui::End();
}

/// The logo's M, one unit high.
constexpr ImVec2 Mark[] = {{0.42f, 0.5248f}, {0.84f, 0}, {0.84f, 0.8815f}, {0.6427f, 1}, {0.6427f, 0.5624f}, {0.42f, 0.8406f},
                           {0.1973f, 0.5624f}, {0.1973f, 1}, {0, 0.8815f}, {0, 0}};

/// The logo and the version, see-through in the bottom corners.
void drawCorners(float alpha) {
    auto* draw = ImGui::GetBackgroundDrawList();
    auto const& screen = ImGui::GetIO().DisplaySize;
    ImU32 const white = IM_COL32(255, 255, 255, int(135 * alpha)), black = IM_COL32(0, 0, 0, int(135 * alpha));

    float const height = px(58);
    ImVec2 const at(px(11), screen.y - px(26) - height);
    ImVec2 points[std::size(Mark)];
    for (size_t i = 0; i < std::size(Mark); ++i) points[i] = {at.x + Mark[i].x * height, at.y + Mark[i].y * height};
    // The edge runs just outside the letter: both are see-through, so an overlap would show.
    ImVec2 edgeLine[std::size(Mark)];
    float const thick = px(2.5f);
    auto normal = [&](size_t i) { // of the side from point i to the next, pointing out
        ImVec2 const from = points[i], to = points[(i + 1) % std::size(Mark)];
        float const x = to.x - from.x, y = to.y - from.y, length = std::hypot(x, y);
        return ImVec2(y / length, -x / length);
    };
    for (size_t i = 0; i < std::size(Mark); ++i) {
        ImVec2 const n = normal((i + std::size(Mark) - 1) % std::size(Mark)), m = normal(i);
        float const reach = thick / 2 / (1 + n.x * m.x + n.y * m.y);
        edgeLine[i] = {points[i].x + (n.x + m.x) * reach, points[i].y + (n.y + m.y) * reach};
    }
    draw->AddPolyline(edgeLine, int(std::size(edgeLine)), black, ImDrawFlags_Closed, thick);
    draw->AddConcavePolyFilled(points, int(std::size(points)), white);

    static std::string const version = App::get().version();
    float const size = px(55), edge = px(1.5f);
    float const width = g_regular->CalcTextSizeA(size, FLT_MAX, 0, version.c_str()).x;
    ImVec2 const text(screen.x - width - px(11), screen.y - px(22) - g_regular->GetFontBaked(size)->Ascent);
    draw->AddText(g_regular, size, {text.x + edge, text.y + edge}, black, version.c_str());
    draw->AddText(g_regular, size, text, white, version.c_str());
}

void applyStyle() {
    static auto& chosenTheme = option("general.interface", "theme");
    theme::apply(chosenTheme.asInt());
    auto& style = ImGui::GetStyle();
    style = ImGuiStyle();
    ImGui::StyleColorsDark(&style);
    style.WindowRounding = style.ChildRounding = style.FrameRounding = style.PopupRounding = style.GrabRounding = 0;
    style.WindowBorderSize = style.ChildBorderSize = 0;
    style.PopupBorderSize = std::max(1.f, px(1)); // popups open over other tabs
    style.WindowPadding = {0, 0};
    style.ScrollbarSize = px(theme::ScrollbarWidth);
    style.ScrollbarPadding = 0;
    style.ScrollbarRounding = 0;
    style.WindowMinSize = {1, 1};
    style.ItemSpacing = {0, 0};
    // Fields end up exactly one row high, so typed and clicked rows line up.
    style.FramePadding = {px(3), (px(theme::Row) - px(theme::FontSize)) / 2};
    style.ButtonTextAlign = {0, 0.5f};
    auto set = [&](ImU32 color, std::initializer_list<ImGuiCol> targets) {
        for (auto which : targets) style.Colors[which] = ImGui::ColorConvertU32ToFloat4(color);
    };
    set(theme::Panel, {ImGuiCol_WindowBg, ImGuiCol_PopupBg});
    set(theme::Text, {ImGuiCol_Text});
    set(theme::TextMuted, {ImGuiCol_TextDisabled});
    set(theme::Field, {ImGuiCol_FrameBg});
    set(theme::FieldHover, {ImGuiCol_FrameBgHovered, ImGuiCol_FrameBgActive});
    static auto& accentOption = option("general.interface", "accent");
    auto const c = accentOption.asColor();
    for (auto which : {ImGuiCol_InputTextCursor, ImGuiCol_SliderGrab, ImGuiCol_SliderGrabActive}) style.Colors[which] = {c.r, c.g, c.b, c.a};
    set(theme::Panel, {ImGuiCol_ScrollbarBg});
    style.Colors[ImGuiCol_ScrollbarGrab] = {c.r, c.g, c.b, 0.5f};
    style.Colors[ImGuiCol_ScrollbarGrabHovered] = style.Colors[ImGuiCol_ScrollbarGrabActive] = {c.r, c.g, c.b, 0.75f};
    style.Colors[ImGuiCol_Border] = {c.r, c.g, c.b, c.a};
    style.Colors[ImGuiCol_TextSelectedBg] = {c.r, c.g, c.b, 0.4f};
}

} // namespace

void setup(std::string const& regularFont, std::string const& boldFont) {
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr; // tab positions are saved in our own config
    g_regular = io.Fonts->AddFontFromFileTTF(regularFont.c_str(), theme::FontSize);
    g_bold = io.Fonts->AddFontFromFileTTF(boldFont.c_str(), theme::FontSize);
    if (!g_regular) g_regular = io.Fonts->AddFontDefault();
    if (!g_bold) g_bold = g_regular;
    io.FontDefault = g_regular;
}

std::string const& searchText() { return g_menu.query; }

ImFont* statusFont(bool bold) { return bold ? g_bold : g_regular; }

void drawMenu() {
    auto& app = App::get();
    auto& io = ImGui::GetIO();
    bool const atRest = g_menu.openness <= 0 || g_menu.openness >= 1;
    if (std::exchange(g_menu.wasOpen, app.menuOpen()) != app.menuOpen() && atRest) scatter(); // turned back halfway: same way back
    g_menu.openness = approach(g_menu.openness, app.menuOpen() ? 1.f : 0.f, io.DeltaTime, animationSeconds());
    if (g_menu.openness <= 0) {
        g_menu.pickingForKey = false;
        g_menu.focusSearch = true;
        return;
    }

    typeToSearch();
    auto& layout = app.layout;
    layout.arrange(theme::TabWidth, theme::Gap);
    // Auto Scale: the same relative size at every resolution. Never larger than fits. Held still while the mouse is down, so the scale
    // setting does not move under it.
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        static auto& wanted = option("general.interface", "scale");
        static auto& automatic = option("general.interface", "auto_scale");
        for (auto& tab : layout.tabs) {
            auto const& rows = std::ranges::find(menuLayout(), tab.id, &MenuTab::name)->rows;
            tab.fullHeight = theme::Row * float(rows.size() + 1);
        }
        float const natural = automatic.asBool() ? io.DisplaySize.y / theme::ReferenceHeight : 1.f;
        g_menu.scale = std::min({wanted.asFloat() * natural,
                                 io.DisplaySize.x / layout.width(theme::TabWidth, theme::Gap),
                                 io.DisplaySize.y / layout.height(theme::Gap)});
    }

    if (!app.menuOpen()) ImGui::ClosePopupsExceptModals();
    // The game reports a click as a finger, and ImGui lifts tooltips out from under a finger.
    io.MouseSource = ImGuiMouseSource_Mouse;
    applyStyle();
    drawCorners(g_menu.openness);
    ImGui::PushFont(g_regular, px(theme::FontSize));
    if (io.MouseDelta.x != 0 || io.MouseDelta.y != 0) g_menu.wheelUntil = 0;
    g_menu.wheelTaken = false;
    for (auto& tab : layout.tabs) drawTab(tab, easeInOut(g_menu.openness));
    ImGui::PopFont();
    if (io.MouseWheel != 0 && !g_menu.wheelTaken) {
        g_menu.wheelOwner = 0;
        g_menu.wheelUntil = ImGui::GetTime() + WheelHold;
    }
    g_menu.searchChanged = false;
}

} // namespace ui
} // namespace metro
