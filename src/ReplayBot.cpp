#include "ReplayBot.hpp"

#include "App.hpp"

#include <Geode/Geode.hpp>
#include <asp/fs/fs.hpp>

#include <algorithm>
#include <random>
#include <utility>

using namespace geode::prelude;

namespace metro {

namespace {

constexpr char const* Extension = ".mhr";
constexpr char const* JsonExtension = ".gdr.json";
constexpr char const* GdrExtension = ".gdr";

asp::fs::Path folder() { return Mod::get()->getSaveDir() / "replays"; }

asp::fs::Path chosenFile(char const* extension = Extension) {
    static auto& name = option("replay.file", "name");
    return folder() / (safeFileName(name.asText()) + extension);
}

/// Our own file with that name, or else one from another bot. Typing the ending picks a certain one.
asp::fs::Path existingFile() {
    for (auto const* extension : {Extension, "", ".gdr2", GdrExtension, JsonExtension, ".json"}) {
        auto path = chosenFile(extension);
        if (path.exists() && !path.isDir()) return path;
    }
    return chosenFile();
}

int firstFrame() {
    static auto& first = option("replay.file", "first");
    return first.asInt();
}

std::string display(asp::fs::PathView path) {
    auto const name = path.filename();
    return name ? name->string() : path.string();
}

void notify(std::string const& text, NotificationIcon icon = NotificationIcon::Success) {
    Notification::create(text, icon)->show();
}

bool write(std::string const& contents, asp::fs::Path const& path) {
    auto made = file::createDirectoryAll(folder());
    auto written = made ? file::writeString(path, contents) : std::move(made);
    if (written) {
        notify("Saved " + display(path));
        return true;
    }
    log::error("Could not save {}: {}", display(path), written.unwrapErr());
    notify("Could not save the replay", NotificationIcon::Error);
    return false;
}

/// Asks first if the file is already there.
void writeOrAsk(std::string contents, asp::fs::Path const& path) {
    if (!path.exists()) {
        write(contents, path);
        return;
    }
    createQuickPopup("MetroHack", "Replace <cy>" + display(path) + "</c>?", "Cancel", "Replace",
                     [contents = std::move(contents), path](FLAlertLayer*, bool yes) { if (yes) write(contents, path); });
}

} // namespace

ReplayBot& ReplayBot::get() {
    static ReplayBot instance;
    return instance;
}

char const* ReplayBot::stateName() const {
    switch (m_state) {
        case State::Idle: return "Replay off";
        case State::WaitingToRecord: return "Records next attempt";
        case State::Recording: return "Recording";
        case State::WaitingToPlay: return "Plays next attempt";
        case State::Playing: return m_replay.finished() ? "Replay finished" : "Playing";
    }
    return "";
}

void ReplayBot::switched() {
    static auto& record = feature("replay.record");
    static auto& play = feature("replay.play");
    // Let go of whatever the replay was holding.
    if (auto* layer = PlayLayer::get(); layer && m_state == State::Playing && !play.active()) hold(layer, {});

    if (record.active()) {
        if (m_state != State::Recording) m_state = State::WaitingToRecord;
    } else if (play.active()) {
        if (m_state == State::Playing) return;
        if (m_replay.empty() && !loadFile(true)) {
            App::get().setEnabled(play, false);
            notify("Nothing to play. Record something or load a file.", NotificationIcon::Error);
            return;
        }
        m_state = State::WaitingToPlay;
    } else {
        stop();
        return;
    }
    m_pending.clear();

    // Its presses land between physics steps, which a recording cannot reproduce.
    // Either of these two settings turns that off.
    if (auto* cbf = Loader::get()->getLoadedMod("syzzi.click_between_frames")) {
        auto on = [cbf](char const* setting) { return cbf->hasSetting(setting) && cbf->getSettingValue<bool>(setting); };
        if (!on("soft-toggle") && !on("click-on-steps")) {
            notify("Click Between Frames can make replays drift. Turn on Click on Steps in its settings.",
                   NotificationIcon::Warning);
        }
    }
}

bool ReplayBot::capture(bool down, int button, bool player1) {
    if (m_injecting) return false;
    static auto& block = feature("replay.block_input");
    if (m_state == State::Playing) return block.active();
    if (m_state != State::Recording || button < 1 || button > 3) return false;
    m_pending.push_back({0, button, down, !player1});
    return true;
}

// Progress can stay the same for several steps, so the repeats are counted too.
std::uint64_t ReplayBot::currentStep(PlayLayer* play) const {
    return (std::uint64_t(play->m_gameState.m_currentProgress) << 4) | std::uint64_t(std::min(m_repeats, 15));
}

void ReplayBot::press(PlayLayer* play, ReplayInput const& input) {
    m_injecting = true;
    play->handleButton(input.down, input.button, !input.player2);
    m_injecting = false;
}

void ReplayBot::hold(PlayLayer* play, HeldButtons const& wanted) {
    auto const current = App::get().session.held; // a copy: pressing changes it
    for (int player = 0; player < 2; ++player) {
        for (int button = 1; button <= 3; ++button) {
            bool const want = wanted[size_t(player)][size_t(button)];
            if (current[size_t(player)][size_t(button)] != want) press(play, {0, button, want, player == 1});
        }
    }
}

void ReplayBot::beforeReset(bool fresh) {
    static auto& record = feature("replay.record");
    static auto& play = feature("replay.play");
    if (!fresh) return;
    if (record.active()) m_replay.seed = std::random_device{}() & 0x7FFFFFFF; // other bots want it to fit an int
    if (record.active() || play.active()) GameToolbox::fast_srand(m_replay.seed);
}

void ReplayBot::afterReset(PlayLayer* play, bool fresh) {
    m_repeats = 0;
    m_lastProgress = play->m_gameState.m_currentProgress;
    if (m_state == State::Idle) return;

    if (fresh) {
        // Again, in case the game picked a new seed while resetting.
        GameToolbox::fast_srand(m_replay.seed);
        play->m_randomSeed = m_replay.seed;
    }
    bool const recording = m_state == State::Recording || (m_state == State::WaitingToRecord && fresh);
    bool const playing = m_state == State::Playing || (m_state == State::WaitingToPlay && fresh);
    if (recording) {
        if (fresh) {
            m_replay.level = play->m_level->m_levelName;
            m_replay.levelID = play->m_level->m_levelID.value();
            m_replay.rate = physicsRate();
        }
        m_replay.cut(fresh ? 0 : currentStep(play), App::get().session.held);
        m_state = State::Recording;
    } else if (playing) {
        if (m_state == State::WaitingToPlay && m_replay.levelID != play->m_level->m_levelID.value()) {
            notify("This replay was recorded on " + m_replay.level, NotificationIcon::Warning);
        } else if (m_state == State::WaitingToPlay && m_replay.rate != physicsRate()) {
            notify(fmt::format("This replay needs Physics TPS {}", m_replay.rate), NotificationIcon::Warning);
        }
        m_state = State::Playing;
        m_replay.rewind();
        hold(play, fresh ? HeldButtons{} : m_replay.seek(currentStep(play)));
    }
}

void ReplayBot::step(PlayLayer* play) {
    auto const progress = std::uint64_t(play->m_gameState.m_currentProgress);
    m_repeats = progress == m_lastProgress ? m_repeats + 1 : 0;
    m_lastProgress = progress;

    if (m_state == State::Recording) {
        for (auto input : std::exchange(m_pending, {})) {
            input.step = currentStep(play);
            m_replay.add(input);
            press(play, input);
        }
    } else if (m_state == State::Playing) {
        while (auto const* input = m_replay.next(currentStep(play))) press(play, *input);
    }
}

void ReplayBot::completed() {
    if (m_state != State::Recording) return;
    static auto& autoSave = feature("replay.auto_save");
    static auto& record = feature("replay.record");
    // Otherwise the next attempt would overwrite the run that just succeeded.
    App::get().setEnabled(record, false);
    if (!autoSave.active()) return notify("Recording finished. Save keeps it.");
    static auto& name = option("replay.file", "name");
    auto path = chosenFile();
    for (int i = 2; path.exists(); ++i) path = folder() / (safeFileName(name.asText()) + " " + std::to_string(i) + Extension);
    write(m_replay.serialize(), path);
}

void ReplayBot::save() {
    if (m_replay.empty()) return notify("Nothing recorded yet", NotificationIcon::Error);
    writeOrAsk(m_replay.serialize(), chosenFile());
}

void ReplayBot::convert(ReplayFormat format) {
    if (m_replay.empty() && !loadFile(true)) return notify("Record or load a replay first", NotificationIcon::Error);
    writeOrAsk(writeReplay(m_replay, format, firstFrame()),
               chosenFile(format == ReplayFormat::GdrJson ? JsonExtension : GdrExtension));
}

bool ReplayBot::loadFile(bool quiet) {
    auto const path = existingFile();
    auto text = file::readString(path);
    auto parsed = text ? readReplay(text.unwrap(), firstFrame()) : std::nullopt;
    if (!parsed) {
        if (!quiet) {
            notify(text ? display(path) + " is not a replay MetroHack can read" : "No file called " + display(path),
                   NotificationIcon::Error);
        }
        return false;
    }
    m_replay = std::move(*parsed);
    return true;
}

void ReplayBot::load() {
    if (m_state == State::Recording || m_state == State::Playing) {
        return notify("Turn off Record and Play first", NotificationIcon::Error);
    }
    if (loadFile(false)) notify("Loaded " + display(existingFile()) + " (" + m_replay.level + ")");
}

void ReplayBot::clear() {
    static auto& record = feature("replay.record");
    static auto& play = feature("replay.play");
    if (play.active()) App::get().setEnabled(play, false);
    m_replay.clear();
    // Half a run is useless, so a running recording starts over with the next attempt.
    m_state = record.active() ? State::WaitingToRecord : State::Idle;
    m_pending.clear();
    notify("Recording cleared");
}

void ReplayBot::remove() {
    auto const path = existingFile();
    if (!path.exists()) return notify("No file called " + display(path), NotificationIcon::Error);
    createQuickPopup("MetroHack", "Delete <cr>" + display(path) + "</c>? This cannot be undone.", "Cancel", "Delete",
                     [path](FLAlertLayer*, bool yes) {
                         if (!yes) return;
                         if (asp::fs::removeFile(path)) notify("Deleted " + display(path));
                         else notify("Could not delete " + display(path), NotificationIcon::Error);
                     });
}

void ReplayBot::openFolder() {
    (void)file::createDirectoryAll(folder());
    file::openFolder(folder());
}

} // namespace metro
