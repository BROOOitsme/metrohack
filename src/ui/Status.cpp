#include "App.hpp"
#include "CheatReport.hpp"
#include "ReplayBot.hpp"
#include "ui/Theme.hpp"
#include "ui/Ui.hpp"

#include <Geode/Geode.hpp>
#include <ctime>
#include <imgui.h>

using namespace geode::prelude;

namespace metro::ui {

namespace {

struct Line {
    std::string text;
    ImU32 dot = 0; ///< 0: no dot
};

std::vector<Line> buildLines(PlayLayer* play) {
    auto& app = App::get();
    auto& session = app.session;
    std::vector<Line> lines;

    static auto& cheats = feature("status.cheats");
    if (cheats.active() && !cheatReport::shownElsewhere()) {
        bool const cheating = registry().anyCheatActive() || app.safety.tainted();
        lines.push_back({cheating ? "Cheats used" : "Clean", cheating ? theme::Cheating : theme::Clean});
    }

    static auto& message = feature("status.message");
    static auto& messageText = option("status.message", "text");
    if (message.active() && !messageText.asText().empty()) lines.push_back({messageText.asText()});

    static auto& fps = feature("status.fps");
    static auto& fpsLabel = option("status.fps", "label");
    if (fps.active()) {
        lines.push_back({fmt::format("{:.0f}{}", ImGui::GetIO().Framerate, fpsLabel.asBool() ? " FPS" : "")});
    }
    static auto& percentage = feature("status.percentage");
    static auto& decimals = option("status.percentage", "decimals");
    if (percentage.active() && !play->m_isPlatformer) {
        lines.push_back({formatPercent(play->getCurrentPercent(), decimals.asInt())});
    }
    static auto& best = feature("status.best");
    if (best.active() && !play->m_isPlatformer) {
        lines.push_back({fmt::format("Best {}%", play->m_level->m_normalPercent.value())});
    }
    static auto& attempts = feature("status.attempts");
    static auto& allTime = option("status.attempts", "total");
    if (attempts.active()) {
        lines.push_back({fmt::format("Attempt {}", allTime.asBool() ? play->m_level->m_attempts.value() : play->m_attempts)});
    }
    static auto& jumps = feature("status.jumps");
    if (jumps.active()) lines.push_back({fmt::format("{} jumps", play->m_jumps)});

    static auto& cps = feature("status.cps");
    static auto& cpsMax = option("status.cps", "max");
    static auto& cpsTotal = option("status.cps", "total");
    if (cps.active()) {
        auto text = fmt::format("{} CPS", session.cps.current(now()));
        if (cpsMax.asBool()) text += fmt::format(" / {} max", session.cps.best());
        if (cpsTotal.asBool()) text += fmt::format(" / {} clicks", session.cps.total());
        lines.push_back({std::move(text)});
    }
    static auto& noclip = feature("level.noclip");
    static auto& accuracy = feature("status.noclip_accuracy");
    static auto& deaths = feature("status.noclip_deaths");
    if (accuracy.active() && noclip.active()) lines.push_back({"Accuracy " + formatPercent(session.noclip.accuracy(), 2)});
    if (deaths.active() && noclip.active()) lines.push_back({fmt::format("{} deaths", session.noclip.deaths())});

    static auto& levelTime = feature("status.level_time");
    if (levelTime.active()) lines.push_back({formatDuration(session.attemptTime)});
    static auto& sessionTime = feature("status.session_time");
    if (sessionTime.active()) lines.push_back({"Session " + formatDuration(now() - session.enteredAt)});

    static auto& clock = feature("status.clock");
    static auto& twelveHour = option("status.clock", "twelve_hour");
    if (clock.active()) {
        std::time_t const stamp = std::time(nullptr);
        if (auto const* t = std::localtime(&stamp)) {
            lines.push_back({formatClock(t->tm_hour, t->tm_min, t->tm_sec, twelveHour.asBool())});
        }
    }
    static auto& replay = feature("status.replay");
    if (replay.active()) lines.push_back({ReplayBot::get().stateName()});
    static auto& frame = feature("status.frame");
    if (frame.active()) lines.push_back({fmt::format("Frame {}", play->m_gameState.m_currentProgress)});
    static auto& velocity = feature("status.velocity");
    if (velocity.active() && play->m_player1) {
        auto* player = play->m_player1;
        // Both in units per 1/60 second. Outside platformer levels the game only keeps a speed setting.
        double const across = play->m_isPlatformer ? player->m_platformerXVelocity : player->m_playerSpeed * 5.770002;
        lines.push_back({fmt::format("Speed X {:.2f}  Y {:.2f}", across, player->m_yVelocity)});
    }
    static auto& dead = feature("status.dead");
    if (dead.active() && play->m_player1 && play->m_player1->m_isDead) lines.push_back({"Dead"});
    static auto& testmode = feature("status.testmode");
    if (testmode.active() && play->m_isTestMode) lines.push_back({"Testmode"});
    static auto& position = feature("status.position");
    if (position.active() && play->m_player1) {
        auto const at = play->m_player1->getPosition();
        lines.push_back({fmt::format("X {:.2f}  Y {:.2f}", at.x, at.y)});
    }
    return lines;
}

} // namespace

void drawStatus() {
    auto* play = PlayLayer::get();
    if (!play || !play->m_level) return;
    auto& app = App::get();
    auto* draw = ImGui::GetBackgroundDrawList(); // under the menu
    ImVec2 const screen = ImGui::GetIO().DisplaySize;

    static auto& tint = option("level.noclip", "tint");
    static auto& tintColor = option("level.noclip", "tint_color");
    float const flash = 1.f - static_cast<float>(now() - app.session.lastHitAt) / 0.25f;
    if (tint.asBool() && flash > 0) {
        auto const c = tintColor.asColor();
        // Not GetColorU32: that would pick up the closed menu's fade.
        draw->AddRectFilled({0, 0}, screen, ImGui::ColorConvertFloat4ToU32({c.r, c.g, c.b, c.a * flash}));
    }

    static auto& hidden = option("status.display", "hidden");
    static auto& corner = option("status.display", "corner");
    static auto& scale = option("status.display", "scale");
    static auto& opacity = option("status.display", "opacity");
    if (hidden.asBool()) return;

    auto const lines = buildLines(play);
    float const size = screen.y / 45.f * scale.asFloat(); // same relative size at every resolution
    float const lineHeight = size * 1.25f, margin = size * 0.6f;
    bool const right = corner.asInt() % 2 == 1, bottom = corner.asInt() >= 2;
    float y = bottom ? screen.y - margin - lineHeight * float(lines.size()) : margin;

    auto fade = [&](ImU32 color) {
        auto v = ImGui::ColorConvertU32ToFloat4(color);
        v.w *= opacity.asFloat();
        return ImGui::ColorConvertFloat4ToU32(v);
    };
    static auto& bold = option("status.display", "font");
    auto* font = statusFont(bold.asInt() == 1);
    for (auto const& line : lines) {
        float const dotSpace = line.dot ? size * 0.9f : 0;
        float const width = font->CalcTextSizeA(size, FLT_MAX, 0, line.text.c_str()).x + dotSpace;
        float const x = right ? screen.x - margin - width : margin;
        if (line.dot) draw->AddCircleFilled({x + size * 0.35f, y + size * 0.55f}, size * 0.3f, fade(line.dot));
        draw->AddText(font, size, {x + dotSpace + 1, y + 1}, fade(IM_COL32(0, 0, 0, 200)), line.text.c_str());
        draw->AddText(font, size, {x + dotSpace, y}, fade(IM_COL32_WHITE), line.text.c_str());
        y += lineHeight;
    }
}

} // namespace metro::ui
